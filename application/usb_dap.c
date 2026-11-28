/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2023-11-11     SecondHandCoder       first version.
 * 2026-11-28     SecondHandCoder       extracted DAP USB module from usb_main.c.
 */

#include "usb_dap.h"
#include "usb_desc.h"
#include "dap_main.h"
#include "completion.h"
#include "rtthread.h"

/* USB dap transfer info */
typedef struct
{
    uint8_t buffer[DAP_PACKET_SIZE]; /* transfer buffer */
    uint16_t buffer_size;            /* transfer buffer size */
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
    usb_dap_reqinfo.cur_req_buffer->buffer_size = (uint16_t)nbytes;
    rt_sem_release(usb_dap_reqinfo.usb_req_sem);
}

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
            if (usb_dap_reqinfo.cur_req_buffer->buffer[0] == ID_DAP_TransferAbort)
            {
                dap_do_abort();
            }
            else
            {
                if (rt_mb_send_wait(usb_dap_reqinfo.usb_req_mailbox,
                                    (rt_ubase_t)usb_dap_reqinfo.cur_req_buffer,
                                    RT_WAITING_FOREVER) == RT_EOK)
                {
                    usb_dap_reqinfo.cur_req_buffer = (usb_transfer_t *)rt_mp_alloc(
                        usb_dap_reqinfo.usb_req_mempool, RT_WAITING_FOREVER);
                }
            }

            if (usb_dap_reqinfo.cur_req_buffer != RT_NULL)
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
            rt_completion_init(&usb_dap_resinfo.send_completion);
            do
            {
                usbd_ep_start_write(0,
                                    DAP_IN_EP,
                                    usb_transfer->buffer,
                                    usb_transfer->buffer_size);
            } while (rt_completion_wait(&usb_dap_resinfo.send_completion, RT_WAITING_FOREVER) !=
                     RT_EOK);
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
            usb_dap_resinfo.cur_res_buffer = (usb_transfer_t *)rt_mp_alloc(
                usb_dap_resinfo.usb_res_mempool, RT_WAITING_FOREVER);
            usb_dap_resinfo.cur_res_buffer->buffer_size = dap_request_handler(
                usb_transfer->buffer, usb_dap_resinfo.cur_res_buffer->buffer, DAP_PACKET_SIZE);
            rt_mp_free(usb_transfer);
            rt_mb_send_wait(usb_dap_resinfo.usb_res_mailbox,
                            (rt_ubase_t)usb_dap_resinfo.cur_res_buffer,
                            RT_WAITING_FOREVER);
        }
    }
}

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

/**
 * @brief Create IPC objects and threads for DAP USB transfer handling.
 */
void usb_dap_thread_init(void)
{
    rt_thread_t tid;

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
    tid = rt_thread_create("dap_process", dap_process_thread, RT_NULL, 1024, 5, 10);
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
}
