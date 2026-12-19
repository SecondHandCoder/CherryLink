/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2023-11-11     SecondHandCoder       first version.
 * 2026-11-28     SecondHandCoder       extracted DAP USB module from usb_main.c.
 * 2026-11-29     SecondHandCoder       add bulk streaming hooks for SPI programmer.
 */

#include "usb_dap.h"
#include "usb_desc.h"
#include "dap_main.h"
#include "completion.h"
#include "rthw.h"
#include "rtthread.h"
#if (DAP_PROG != 0)
#include "prog_main.h"
#endif

#define DAP_TRANSPORT_BULK 0U
#define DAP_TRANSPORT_HID  1U

/* USB dap transfer info */
typedef struct
{
    uint8_t buffer[DAP_PACKET_SIZE]; /* transfer buffer */
    uint16_t buffer_size;            /* transfer buffer size */
    uint8_t transport;               /* DAP_TRANSPORT_BULK or DAP_TRANSPORT_HID */
    uint8_t reserved;
} usb_transfer_t;

/* USB dap request info */
typedef struct
{
    rt_sem_t usb_req_sem;           /* semaphore for USB has a request */
    rt_mp_t usb_req_mempool;        /* mempool for USB transfer data (4-byte aligned) */
    rt_mailbox_t usb_req_mailbox;   /* mailbox for signal and address for pending requests */
    usb_transfer_t *cur_req_buffer; /* current USB request data buffer address */
} usb_dap_req_info_t;

/* USB dap response info */
typedef struct
{
    rt_mp_t usb_res_mempool;              /* mempool for USB transfer data (4-byte aligned) */
    rt_mailbox_t usb_res_mailbox;         /* mailbox for signal and address for pending responses */
    usb_transfer_t *cur_res_buffer;       /* current USB response data buffer address */
    struct rt_completion send_completion; /* USB send completion synchronization flag */
} usb_dap_res_info_t;

static usb_dap_req_info_t usb_dap_reqinfo;
static usb_dap_res_info_t usb_dap_resinfo;
static struct usbd_interface dap_intf;
static volatile uint8_t dap_usb_connected;
static volatile uint8_t dap_res_busy;
static volatile uint8_t dap_bulk_rx_ready;

#if (DAP_HID != 0)
static struct usbd_interface dap_hid_intf;
static uint8_t dap_hid_rx_buf[DAP_HID_PACKET_SIZE] __ALIGNED(4);
static volatile uint8_t dap_hid_rx_ready;
static volatile uint16_t dap_hid_rx_len;
static uint8_t dap_hid_idle_rate;
static uint8_t dap_hid_protocol;
#endif

#if (DAP_PROG != 0)
static volatile uint8_t dap_stream_active;
static volatile uint8_t dap_stream_in_need_zlp;
static volatile uint32_t dap_stream_out_len;
static struct rt_completion dap_stream_in_comp;
static struct rt_completion dap_stream_out_comp;
static struct rt_completion dap_stream_done_comp;
#endif

static void dap_out_callback(uint8_t busid, uint8_t ep, uint32_t nbytes);
static void dap_in_callback(uint8_t busid, uint8_t ep, uint32_t nbytes);

static struct usbd_endpoint dap_out_ep = {
    .ep_addr = DAP_OUT_EP,
    .ep_cb = dap_out_callback,
};

static struct usbd_endpoint dap_in_ep = {
    .ep_addr = DAP_IN_EP,
    .ep_cb = dap_in_callback,
};

#if (DAP_HID != 0)
static void dap_hid_out_callback(uint8_t busid, uint8_t ep, uint32_t nbytes);
static void dap_hid_in_callback(uint8_t busid, uint8_t ep, uint32_t nbytes);

static struct usbd_endpoint dap_hid_out_ep = {
    .ep_addr = DAP_HID_OUT_EP,
    .ep_cb = dap_hid_out_callback,
};

static struct usbd_endpoint dap_hid_in_ep = {
    .ep_addr = DAP_HID_IN_EP,
    .ep_cb = dap_hid_in_callback,
};

/**
 * @brief Handle HID class-specific control requests on EP0 for CMSIS-DAP v1 interface.
 *
 * @param busid USB bus index.
 * @param setup Setup packet.
 * @param data  Pointer to EP0 data buffer.
 * @param len   Pointer to data length.
 *
 * @return 0 on success, -1 if unsupported.
 */
static int dap_hid_class_request_handler(uint8_t busid,
                                         struct usb_setup_packet *setup,
                                         uint8_t **data,
                                         uint32_t *len)
{
    (void)busid;

    switch (setup->bRequest)
    {
        case 0x01U: /* GET_REPORT */
        {
            uint32_t report_len =
                (setup->wLength < DAP_HID_PACKET_SIZE) ? setup->wLength : DAP_HID_PACKET_SIZE;

            if (report_len > 0U)
            {
                rt_memset(*data, 0, report_len);
            }
            *len = report_len;
            return 0;
        }
        case 0x02U: /* GET_IDLE */
            (*data)[0] = dap_hid_idle_rate;
            *len = 1U;
            return 0;
        case 0x03U: /* GET_PROTOCOL */
            (*data)[0] = dap_hid_protocol;
            *len = 1U;
            return 0;
        case 0x09U: /* SET_REPORT */
            return 0;
        case 0x0AU: /* SET_IDLE */
            dap_hid_idle_rate = (uint8_t)(setup->wValue >> 8);
            return 0;
        case 0x0BU: /* SET_PROTOCOL */
            dap_hid_protocol = (uint8_t)(setup->wValue & 0xFFU);
            return 0;
        default:
            return -1;
    }
}
#endif

#if (DAP_PROG != 0)
/**
 * @brief Check whether a request packet enters programmer bulk streaming mode.
 *
 * @param buf Request buffer.
 * @param len Received packet length.
 *
 * @return 1 if streaming command, 0 otherwise.
 */
static uint8_t is_prog_stream_cmd(const uint8_t *buf, uint16_t len)
{
    if ((len >= 2U) && (buf[0] == PROG_CMD_VENDOR_ID) &&
        ((buf[1] == PROG_SUB_SPI_READ_STREAM) || (buf[1] == PROG_SUB_SPI_WRITE_STREAM) ||
         (buf[1] == PROG_SUB_ISD_READ_STREAM) || (buf[1] == PROG_SUB_ISD_WRITE_STREAM)))
    {
        return 1U;
    }
    return 0U;
}
#endif

/**
 * @brief USB DAP Bulk-OUT completion callback.
 *
 * @param busid  USB bus index.
 * @param ep     USB endpoint address.
 * @param nbytes Size of received request packet.
 */
static void dap_out_callback(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    (void)busid;
    (void)ep;
#if (DAP_PROG != 0)
    if (dap_stream_active)
    {
        dap_stream_out_len = nbytes;
        rt_completion_done(&dap_stream_out_comp);
        return;
    }
#endif
    usb_dap_reqinfo.cur_req_buffer->buffer_size = (uint16_t)nbytes;
    usb_dap_reqinfo.cur_req_buffer->transport = DAP_TRANSPORT_BULK;
    dap_bulk_rx_ready = 1U;
    rt_sem_release(usb_dap_reqinfo.usb_req_sem);
}

#if (DAP_HID != 0)
/**
 * @brief USB DAP HID Interrupt-OUT completion callback.
 *
 * @param busid  USB bus index.
 * @param ep     USB endpoint address.
 * @param nbytes Size of received HID report.
 */
static void dap_hid_out_callback(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    (void)busid;
    (void)ep;
    dap_hid_rx_len = (uint16_t)nbytes;
    dap_hid_rx_ready = 1U;
    rt_sem_release(usb_dap_reqinfo.usb_req_sem);
}

/**
 * @brief USB DAP HID Interrupt-IN completion callback (fixed 64-byte report, no ZLP).
 *
 * @param busid  USB bus index.
 * @param ep     USB endpoint address.
 * @param nbytes Size of transmitted HID report.
 */
static void dap_hid_in_callback(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    (void)busid;
    (void)ep;
    (void)nbytes;
    rt_completion_done(&usb_dap_resinfo.send_completion);
}
#endif

/**
 * @brief USB DAP Bulk-IN completion callback.
 *
 * @param busid  USB bus index.
 * @param ep     USB endpoint address.
 * @param nbytes Size of transmitted response packet.
 */
static void dap_in_callback(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    (void)ep;
#if (DAP_PROG != 0)
    if (dap_stream_active)
    {
        if (dap_stream_in_need_zlp && dap_usb_connected)
        {
            dap_stream_in_need_zlp = 0U;
            if (usbd_ep_start_write(busid, DAP_IN_EP, NULL, 0) == 0)
            {
                return;
            }
        }
        dap_stream_in_need_zlp = 0U;
        rt_completion_done(&dap_stream_in_comp);
        return;
    }
#endif
    if (((nbytes % DAP_PACKET_SIZE) == 0U) && (nbytes > 0U))
    {
        /* Send ZLP */
        usbd_ep_start_write(busid, DAP_IN_EP, NULL, 0);
    }
    else
    {
        rt_completion_done(&usb_dap_resinfo.send_completion);
    }
}

/**
 * @brief USB DAP request dispatch thread.
 *
 * @param arg Unused thread argument.
 */
static void usb_dap_req_thread(void *arg)
{
    (void)arg;

    while (1)
    {
        if (rt_sem_take(usb_dap_reqinfo.usb_req_sem, RT_WAITING_FOREVER) == RT_EOK)
        {
            uint8_t src = DAP_TRANSPORT_BULK;

#if (DAP_HID != 0)
            rt_base_t level = rt_hw_interrupt_disable();

            if (dap_bulk_rx_ready)
            {
                dap_bulk_rx_ready = 0U;
                src = DAP_TRANSPORT_BULK;
            }
            else if (dap_hid_rx_ready)
            {
                dap_hid_rx_ready = 0U;
                src = DAP_TRANSPORT_HID;
            }
            else
            {
                rt_hw_interrupt_enable(level);
                continue;
            }
            rt_hw_interrupt_enable(level);

            if (src == DAP_TRANSPORT_HID)
            {
                uint16_t rx_len = dap_hid_rx_len;

                if ((rx_len > 0U) && (dap_hid_rx_buf[0] == ID_DAP_TransferAbort))
                {
                    dap_do_abort();
                    if (dap_usb_connected)
                    {
                        usbd_ep_start_read(
                            0, DAP_HID_OUT_EP, dap_hid_rx_buf, DAP_HID_PACKET_SIZE);
                    }
                }
                else if (rx_len > 0U)
                {
                    usb_transfer_t *hid_req = (usb_transfer_t *)rt_mp_alloc(
                        usb_dap_reqinfo.usb_req_mempool, RT_WAITING_FOREVER);

                    if (hid_req != RT_NULL)
                    {
                        uint16_t copy_len =
                            (rx_len > DAP_HID_PACKET_SIZE) ? DAP_HID_PACKET_SIZE : rx_len;

                        rt_memcpy(hid_req->buffer, dap_hid_rx_buf, copy_len);
                        if (copy_len < DAP_HID_PACKET_SIZE)
                        {
                            rt_memset(hid_req->buffer + copy_len,
                                      0,
                                      DAP_HID_PACKET_SIZE - copy_len);
                        }
                        hid_req->buffer_size = copy_len;
                        hid_req->transport = DAP_TRANSPORT_HID;
                    }

                    /* Re-arm HID OUT before mailbox send so abort can be received promptly */
                    if (dap_usb_connected)
                    {
                        usbd_ep_start_read(
                            0, DAP_HID_OUT_EP, dap_hid_rx_buf, DAP_HID_PACKET_SIZE);
                    }

                    if (hid_req != RT_NULL)
                    {
                        if (rt_mb_send_wait(usb_dap_reqinfo.usb_req_mailbox,
                                            (rt_ubase_t)hid_req,
                                            RT_WAITING_FOREVER) != RT_EOK)
                        {
                            rt_mp_free(hid_req);
                        }
                    }
                }
                else
                {
                    if (dap_usb_connected)
                    {
                        usbd_ep_start_read(
                            0, DAP_HID_OUT_EP, dap_hid_rx_buf, DAP_HID_PACKET_SIZE);
                    }
                }
                continue;
            }
#else
            dap_bulk_rx_ready = 0U;
#endif

            if (usb_dap_reqinfo.cur_req_buffer->buffer[0] == ID_DAP_TransferAbort)
            {
                dap_do_abort();
            }
            else
            {
#if (DAP_PROG != 0)
                uint8_t enter_stream = is_prog_stream_cmd(
                    usb_dap_reqinfo.cur_req_buffer->buffer,
                    usb_dap_reqinfo.cur_req_buffer->buffer_size);

                if (enter_stream)
                {
                    rt_base_t stream_level;

                    /* Wait until any previous standard DAP response finishes IN transfer */
                    while (dap_res_busy && dap_usb_connected)
                    {
                        rt_thread_mdelay(1);
                    }
                    stream_level = rt_hw_interrupt_disable();
                    rt_completion_init(&dap_stream_done_comp);
                    rt_completion_init(&dap_stream_in_comp);
                    rt_completion_init(&dap_stream_out_comp);
                    dap_stream_in_need_zlp = 0U;
                    dap_stream_out_len = 0U;
                    dap_stream_active = 1U;
                    rt_hw_interrupt_enable(stream_level);
                }
#endif
                if (rt_mb_send_wait(usb_dap_reqinfo.usb_req_mailbox,
                                    (rt_ubase_t)usb_dap_reqinfo.cur_req_buffer,
                                    RT_WAITING_FOREVER) == RT_EOK)
                {
#if (DAP_PROG != 0)
                    if (enter_stream)
                    {
                        rt_completion_wait(&dap_stream_done_comp, RT_WAITING_FOREVER);
                    }
#endif
                    usb_dap_reqinfo.cur_req_buffer = (usb_transfer_t *)rt_mp_alloc(
                        usb_dap_reqinfo.usb_req_mempool, RT_WAITING_FOREVER);
                }
            }

            if ((usb_dap_reqinfo.cur_req_buffer != RT_NULL) && dap_usb_connected)
            {
                usbd_ep_start_read(0,
                                   DAP_OUT_EP,
                                   usb_dap_reqinfo.cur_req_buffer->buffer,
                                   DAP_PACKET_SIZE);
            }
        }
    }
}

/**
 * @brief USB DAP response transmit thread.
 *
 * @param arg Unused thread argument.
 */
static void usb_dap_res_thread(void *arg)
{
    usb_transfer_t *usb_transfer;
    (void)arg;

    while (1)
    {
        if (rt_mb_recv(usb_dap_resinfo.usb_res_mailbox,
                       (rt_ubase_t *)&usb_transfer,
                       RT_WAITING_FOREVER) == RT_EOK)
        {
            uint8_t ep = DAP_IN_EP;

#if (DAP_HID != 0)
            if (usb_transfer->transport == DAP_TRANSPORT_HID)
            {
                ep = DAP_HID_IN_EP;
            }
#endif
            dap_res_busy = 1U;
            rt_completion_init(&usb_dap_resinfo.send_completion);
            do
            {
                if (!dap_usb_connected)
                {
                    break;
                }
                if (usbd_ep_start_write(0,
                                        ep,
                                        usb_transfer->buffer,
                                        usb_transfer->buffer_size) != 0)
                {
                    break;
                }
            } while (rt_completion_wait(&usb_dap_resinfo.send_completion,
                                        rt_tick_from_millisecond(500)) != RT_EOK);
            dap_res_busy = 0U;
            rt_mp_free(usb_transfer);
        }
    }
}

/**
 * @brief USB DAP command processing thread.
 *
 * @param arg Unused thread argument.
 */
static void dap_process_thread(void *arg)
{
    usb_transfer_t *usb_transfer;
    (void)arg;

    while (1)
    {
        if (rt_mb_recv(usb_dap_reqinfo.usb_req_mailbox,
                       (rt_ubase_t *)&usb_transfer,
                       RT_WAITING_FOREVER) == RT_EOK)
        {
            uint8_t transport = usb_transfer->transport;
            uint16_t max_pkt_size = DAP_PACKET_SIZE;
            uint16_t resp_len;

#if (DAP_HID != 0)
            if (transport == DAP_TRANSPORT_HID)
            {
                max_pkt_size = DAP_HID_PACKET_SIZE;
            }
#endif
            usb_dap_resinfo.cur_res_buffer = (usb_transfer_t *)rt_mp_alloc(
                usb_dap_resinfo.usb_res_mempool, RT_WAITING_FOREVER);
            resp_len = dap_request_handler(usb_transfer->buffer,
                                           usb_dap_resinfo.cur_res_buffer->buffer,
                                           max_pkt_size,
                                           (transport == DAP_TRANSPORT_HID) ? 1U : 0U);
            rt_mp_free(usb_transfer);

            if (resp_len == 0U)
            {
                rt_mp_free(usb_dap_resinfo.cur_res_buffer);
            }
            else
            {
#if (DAP_HID != 0)
                if (transport == DAP_TRANSPORT_HID)
                {
                    if (resp_len > DAP_HID_PACKET_SIZE)
                    {
                        resp_len = DAP_HID_PACKET_SIZE;
                    }
                    if (resp_len < DAP_HID_PACKET_SIZE)
                    {
                        rt_memset(usb_dap_resinfo.cur_res_buffer->buffer + resp_len,
                                  0,
                                  DAP_HID_PACKET_SIZE - resp_len);
                    }
                    resp_len = DAP_HID_PACKET_SIZE;
                }
#endif
                usb_dap_resinfo.cur_res_buffer->buffer_size = resp_len;
                usb_dap_resinfo.cur_res_buffer->transport = transport;
                rt_mb_send_wait(usb_dap_resinfo.usb_res_mailbox,
                                (rt_ubase_t)usb_dap_resinfo.cur_res_buffer,
                                RT_WAITING_FOREVER);
            }
        }
    }
}

#if (DAP_PROG != 0)
/**
 * @brief Submit an asynchronous Bulk-IN buffer transfer in programmer streaming mode.
 *
 * @param buf      4-byte aligned transmit buffer.
 * @param len      Number of bytes to send.
 * @param send_zlp Non-zero appends a ZLP when len is a multiple of DAP_PACKET_SIZE.
 *
 * @return 0 on success, negative error code on failure.
 */
int usb_dap_stream_write_start(const uint8_t *buf, uint32_t len, uint8_t send_zlp)
{
    rt_base_t level;
    int ret;

    if (!dap_usb_connected || !dap_stream_active)
    {
        return -1;
    }

    level = rt_hw_interrupt_disable();
    rt_completion_init(&dap_stream_in_comp);
    dap_stream_in_need_zlp = (send_zlp && ((len % DAP_PACKET_SIZE) == 0U) && (len > 0U)) ? 1U : 0U;
    ret = usbd_ep_start_write(0, DAP_IN_EP, buf, len);
    if (ret != 0)
    {
        dap_stream_in_need_zlp = 0U;
    }
    rt_hw_interrupt_enable(level);

    return ret;
}

/**
 * @brief Wait for the active Bulk-IN stream transfer to complete.
 *
 * @param timeout_ms Timeout in milliseconds.
 *
 * @return 0 on success, -1 on timeout or disconnect.
 */
int usb_dap_stream_write_wait(uint32_t timeout_ms)
{
    if (!dap_usb_connected)
    {
        return -1;
    }
    if (rt_completion_wait(&dap_stream_in_comp, rt_tick_from_millisecond(timeout_ms)) != RT_EOK)
    {
        return -1;
    }
    return dap_usb_connected ? 0 : -1;
}

/**
 * @brief Perform a synchronous Bulk-IN stream transfer.
 *
 * @param buf        4-byte aligned transmit buffer.
 * @param len        Number of bytes to send.
 * @param send_zlp   Non-zero appends a ZLP when len is a multiple of DAP_PACKET_SIZE.
 * @param timeout_ms Timeout in milliseconds.
 *
 * @return 0 on success, -1 on failure.
 */
int usb_dap_stream_write(const uint8_t *buf, uint32_t len, uint8_t send_zlp, uint32_t timeout_ms)
{
    if (usb_dap_stream_write_start(buf, len, send_zlp) != 0)
    {
        return -1;
    }
    return usb_dap_stream_write_wait(timeout_ms);
}

/**
 * @brief Submit an asynchronous Bulk-OUT buffer read in programmer streaming mode.
 *
 * @param buf     4-byte aligned receive buffer.
 * @param max_len Maximum bytes to receive in this transfer.
 *
 * @return 0 on success, negative error code on failure.
 */
int usb_dap_stream_read_start(uint8_t *buf, uint32_t max_len)
{
    rt_base_t level;
    int ret;

    if (!dap_usb_connected || !dap_stream_active)
    {
        return -1;
    }

    level = rt_hw_interrupt_disable();
    rt_completion_init(&dap_stream_out_comp);
    dap_stream_out_len = 0U;
    ret = usbd_ep_start_read(0, DAP_OUT_EP, buf, max_len);
    rt_hw_interrupt_enable(level);

    return ret;
}

/**
 * @brief Wait for the active Bulk-OUT stream read to complete.
 *
 * @param actual_len Output actual received byte count.
 * @param timeout_ms Timeout in milliseconds.
 *
 * @return 0 on success, -1 on timeout or disconnect.
 */
int usb_dap_stream_read_wait(uint32_t *actual_len, uint32_t timeout_ms)
{
    if (!dap_usb_connected)
    {
        return -1;
    }
    if (rt_completion_wait(&dap_stream_out_comp, rt_tick_from_millisecond(timeout_ms)) != RT_EOK)
    {
        return -1;
    }
    if (!dap_usb_connected)
    {
        return -1;
    }
    if (actual_len != RT_NULL)
    {
        *actual_len = dap_stream_out_len;
    }
    return 0;
}

/**
 * @brief Perform a synchronous Bulk-OUT stream read.
 *
 * @param buf        4-byte aligned receive buffer.
 * @param max_len    Maximum bytes to receive.
 * @param actual_len Output actual received byte count.
 * @param timeout_ms Timeout in milliseconds.
 *
 * @return 0 on success, -1 on failure.
 */
int usb_dap_stream_read(uint8_t *buf,
                        uint32_t max_len,
                        uint32_t *actual_len,
                        uint32_t timeout_ms)
{
    if (usb_dap_stream_read_start(buf, max_len) != 0)
    {
        return -1;
    }
    return usb_dap_stream_read_wait(actual_len, timeout_ms);
}

/**
 * @brief Exit programmer streaming mode and re-arm standard 512 B DAP Bulk-OUT reception.
 */
void usb_dap_stream_finish(void)
{
    rt_base_t level = rt_hw_interrupt_disable();

    dap_stream_active = 0U;
    dap_stream_in_need_zlp = 0U;
    rt_hw_interrupt_enable(level);

    rt_completion_done(&dap_stream_done_comp);
}
#endif /* DAP_PROG != 0 */

/**
 * @brief Register WinUSB DAP interface and bulk endpoints.
 *
 * @param busid USB bus index.
 */
void usb_dap_register(uint8_t busid)
{
    usbd_add_interface(busid, &dap_intf);
    usbd_add_endpoint(busid, &dap_out_ep);
    usbd_add_endpoint(busid, &dap_in_ep);
}

#if (DAP_HID != 0)
/**
 * @brief Register CMSIS-DAP v1 HID interface and interrupt endpoints.
 *
 * @param busid USB bus index.
 */
void usb_dap_hid_register(uint8_t busid)
{
    uint32_t report_len = 0U;

    dap_hid_intf.class_interface_handler = dap_hid_class_request_handler;
    dap_hid_intf.hid_report_descriptor = usb_desc_get_dap_hid_report(&report_len);
    dap_hid_intf.hid_report_descriptor_len = report_len;

    usbd_add_interface(busid, &dap_hid_intf);
    usbd_add_endpoint(busid, &dap_hid_in_ep);
    usbd_add_endpoint(busid, &dap_hid_out_ep);
}
#endif

/**
 * @brief Create IPC objects and threads for DAP USB transfer handling.
 */
void usb_dap_thread_init(void)
{
    rt_thread_t tid;

    dap_usb_connected = 0U;
    dap_res_busy = 0U;
    dap_bulk_rx_ready = 0U;
#if (DAP_HID != 0)
    dap_hid_rx_ready = 0U;
    dap_hid_rx_len = 0U;
    dap_hid_idle_rate = 0U;
    dap_hid_protocol = 1U;
#endif
#if (DAP_PROG != 0)
    dap_stream_active = 0U;
    dap_stream_in_need_zlp = 0U;
    dap_stream_out_len = 0U;
    rt_completion_init(&dap_stream_in_comp);
    rt_completion_init(&dap_stream_out_comp);
    rt_completion_init(&dap_stream_done_comp);
#endif

    // usb req
    usb_dap_reqinfo.usb_req_sem = rt_sem_create("usb_reqsem", 0, RT_IPC_FLAG_FIFO);
    RT_ASSERT(usb_dap_reqinfo.usb_req_sem != RT_NULL);
    usb_dap_reqinfo.usb_req_mailbox =
        rt_mb_create("usb_reqmb", DAP_PACKET_COUNT, RT_IPC_FLAG_FIFO);
    RT_ASSERT(usb_dap_reqinfo.usb_req_mailbox != RT_NULL);
    usb_dap_reqinfo.usb_req_mempool =
        rt_mp_create("usb_reqmp", DAP_PACKET_COUNT, sizeof(usb_transfer_t));
    RT_ASSERT(usb_dap_reqinfo.usb_req_mempool != RT_NULL);

    tid = rt_thread_create("usb_dap_req", usb_dap_req_thread, RT_NULL, 512, 3, 10);
    if (tid != RT_NULL)
    {
        rt_thread_startup(tid);
    }

    // usb res
    rt_completion_init(&usb_dap_resinfo.send_completion);
    usb_dap_resinfo.usb_res_mailbox =
        rt_mb_create("usb_resmb", DAP_PACKET_COUNT, RT_IPC_FLAG_FIFO);
    RT_ASSERT(usb_dap_resinfo.usb_res_mailbox != RT_NULL);
    usb_dap_resinfo.usb_res_mempool =
        rt_mp_create("usb_resmp", DAP_PACKET_COUNT, sizeof(usb_transfer_t));
    RT_ASSERT(usb_dap_resinfo.usb_res_mempool != RT_NULL);

    tid = rt_thread_create("usb_dap_res", usb_dap_res_thread, RT_NULL, 512, 3, 10);
    if (tid != RT_NULL)
    {
        rt_thread_startup(tid);
    }

    // usb dap
    tid = rt_thread_create("dap_process", dap_process_thread, RT_NULL, 1536, 5, 10);
    if (tid != RT_NULL)
    {
        rt_thread_startup(tid);
    }
}

/**
 * @brief Arm initial DAP Bulk-OUT transfer once USB is configured.
 */
void usb_dap_transfer_start(void)
{
    dap_usb_connected = 1U;
    dap_bulk_rx_ready = 0U;
#if (DAP_HID != 0)
    dap_hid_rx_ready = 0U;
    dap_hid_rx_len = 0U;
#endif
#if (DAP_PROG != 0)
    dap_stream_active = 0U;
    dap_stream_in_need_zlp = 0U;
    rt_completion_done(&dap_stream_done_comp);
#endif
    if (usb_dap_reqinfo.cur_req_buffer == RT_NULL)
    {
        usb_dap_reqinfo.cur_req_buffer =
            (usb_transfer_t *)rt_mp_alloc(usb_dap_reqinfo.usb_req_mempool, 0);
    }
    if (usb_dap_reqinfo.cur_req_buffer != RT_NULL)
    {
        usbd_ep_start_read(
            0, DAP_OUT_EP, usb_dap_reqinfo.cur_req_buffer->buffer, DAP_PACKET_SIZE);
    }
#if (DAP_HID != 0)
    usbd_ep_start_read(0, DAP_HID_OUT_EP, dap_hid_rx_buf, DAP_HID_PACKET_SIZE);
#endif
}

/**
 * @brief Abort pending DAP/programmer USB waits when USB bus resets or disconnects.
 */
void usb_dap_usb_reset(void)
{
    rt_base_t level = rt_hw_interrupt_disable();

    dap_usb_connected = 0U;
    dap_bulk_rx_ready = 0U;
#if (DAP_HID != 0)
    dap_hid_rx_ready = 0U;
    dap_hid_rx_len = 0U;
#endif
#if (DAP_PROG != 0)
    dap_stream_in_need_zlp = 0U;
    dap_stream_out_len = 0U;
#endif
    rt_hw_interrupt_enable(level);

    rt_completion_done(&usb_dap_resinfo.send_completion);
#if (DAP_PROG != 0)
    rt_completion_done(&dap_stream_in_comp);
    rt_completion_done(&dap_stream_out_comp);
    rt_completion_done(&dap_stream_done_comp);
    prog_on_usb_reset();
#endif
}
