/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2023-11-11     SecondHandCoder       first version.
 * 2026-11-28     SecondHandCoder       extracted CDC bridge module from usb_main.c.
 */

#include "usb_desc.h"
#include "usb_cdc.h"
#include "app_led.h"
#include "ch32f205_cdc_uart.h"
#include "completion.h"
#include "rthw.h"
#include "rtthread.h"

#if (DAP_UART != 0) && !defined(DEBUG)
#define CDC_BRIDGE_ENABLE 1
#else
#define CDC_BRIDGE_ENABLE 0
#endif

#if (DAP_UART != 0)
static struct usbd_interface cdc_ctrl_intf;
static struct usbd_interface cdc_data_intf;

/* default serial config 115200 8-n-1 */
static struct cdc_line_coding g_cdc_lincoding = {115200, 0, 0, 8};

static void usbd_cdc_acm_bulk_out(uint8_t busid, uint8_t ep, uint32_t nbytes);
static void usbd_cdc_acm_bulk_in(uint8_t busid, uint8_t ep, uint32_t nbytes);

static struct usbd_endpoint cdc_out_ep = {
    .ep_addr = CDC_OUT_EP,
    .ep_cb = usbd_cdc_acm_bulk_out,
};

static struct usbd_endpoint cdc_in_ep = {
    .ep_addr = CDC_IN_EP,
    .ep_cb = usbd_cdc_acm_bulk_in,
};
#endif

#if CDC_BRIDGE_ENABLE
#define CDC_RX_BUF_SIZE    (2048U)
#define CDC_RX_BUF_MASK    (CDC_RX_BUF_SIZE - 1U)
#define CDC_USB_IN_MAX_LEN (1024U)

static USB_MEM_ALIGNX uint8_t cdc_tx_buf[2][DAP_PACKET_SIZE];
static volatile uint16_t cdc_tx_len[2];
static volatile uint8_t cdc_usb_out_idx;
static volatile uint8_t cdc_uart_tx_idx;
static volatile uint8_t cdc_usb_out_armed;
static volatile uint8_t cdc_uart_tx_busy;
static volatile uint8_t cdc_reconfig_req;
static volatile uint8_t cdc_reconfig_active;
static volatile uint8_t cdc_usb_connected;
static volatile uint8_t cdc_prog_suspended;
static volatile uint8_t cdc_resume_req;
static struct cdc_line_coding cdc_pending_lc;
static struct rt_semaphore cdc_tx_sem;

static USB_MEM_ALIGNX uint8_t cdc_rx_dma_buf[CDC_RX_BUF_SIZE];
static USB_MEM_ALIGNX uint8_t cdc_usb_in_buf[CDC_USB_IN_MAX_LEN];
static uint32_t cdc_rx_last_pos;
static volatile uint32_t cdc_rx_write_pos;
static volatile uint32_t cdc_rx_read_pos;
static volatile uint32_t cdc_rx_overrun;
static volatile uint8_t cdc_usb_in_need_zlp;
static volatile uint8_t cdc_usb_in_busy;
static volatile uint8_t cdc_rx_strip_parity;
static struct rt_semaphore cdc_rx_sem;
static struct rt_completion cdc_usb_in_comp;
#elif (DAP_UART != 0)
static USB_MEM_ALIGNX uint8_t cdc_dummy_rx_buf[DAP_PACKET_SIZE];
static volatile uint8_t cdc_prog_suspended;
#endif

#if CDC_BRIDGE_ENABLE
/**
 * @brief Start USART TX DMA transfer for a contiguous buffer.
 *
 * @param data Pointer to TX source buffer.
 * @param len  Number of bytes to transmit.
 */
static void usart_send_bydma(const uint8_t *data, uint16_t len)
{
    app_led_activity();
    USART_DMA_TX_DIS();
    USART_DMA_TX_BUFFER((uint32_t)data);
    USART_DMA_TX_NUM(len);
    USART_DMA_TX_CLR_STATUS();
    USART_DMA_TX_EN();
}

/**
 * @brief Abort any pending CDC Bulk-IN transfer wait from USB ISR context.
 */
static void cdc_usb_in_abort_from_isr(void)
{
    cdc_usb_in_need_zlp = 0U;
    cdc_usb_in_busy = 0U;
    rt_completion_done(&cdc_usb_in_comp);
}

/**
 * @brief Sample circular RX DMA counter and advance monotonic RX write index.
 */
static void cdc_rx_poll_dma(void)
{
    rt_base_t level = rt_hw_interrupt_disable();
    uint32_t cntr;
    uint32_t cur_pos;
    uint32_t delta;

    if (cdc_reconfig_active || cdc_prog_suspended)
    {
        rt_hw_interrupt_enable(level);
        return;
    }

    cntr = USART_DMA_RX_GET_NUM();
    cur_pos = (CDC_RX_BUF_SIZE - cntr) & CDC_RX_BUF_MASK;
    delta = (cur_pos - cdc_rx_last_pos) & CDC_RX_BUF_MASK;

    if (delta > 0U)
    {
        uint32_t avail;

        cdc_rx_last_pos = cur_pos;
        cdc_rx_write_pos += delta;
        avail = cdc_rx_write_pos - cdc_rx_read_pos;
        if (avail > CDC_RX_BUF_SIZE)
        {
            cdc_rx_overrun += avail - CDC_RX_BUF_SIZE;
            cdc_rx_read_pos = cdc_rx_write_pos - CDC_RX_BUF_SIZE;
        }
    }
    rt_hw_interrupt_enable(level);
}

/**
 * @brief USART interrupt handler for IDLE and line error events in Release CDC mode.
 */
void USART_IRQ_HANDLE(void)
{
    uint32_t sr;

    rt_interrupt_enter();

    sr = USART_BASE->STATR;
    if (sr & (USART_STATR_IDLE | USART_STATR_ORE | USART_STATR_FE | USART_STATR_NE |
              USART_STATR_PE))
    {
        (void)USART_BASE->DATAR;
        cdc_rx_poll_dma();
        rt_sem_release(&cdc_rx_sem);
    }

    rt_interrupt_leave();
}

/**
 * @brief USART RX DMA interrupt handler for half-transfer and transfer-complete events.
 */
void USART_DMA_RX_HANDLE(void)
{
    uint8_t woken = 0U;

    rt_interrupt_enter();

    if (USART_DMA_RX_GET_HALF_STATUS())
    {
        USART_DMA_RX_CLR_HALF_STATUS();
        woken = 1U;
    }
    if (USART_DMA_RX_GET_FULL_STATUS())
    {
        USART_DMA_RX_CLR_FULL_STATUS();
        woken = 1U;
    }
    if (woken)
    {
        cdc_rx_poll_dma();
        rt_sem_release(&cdc_rx_sem);
    }

    rt_interrupt_leave();
}

/**
 * @brief USART TX DMA completion handler — advances ping-pong TX slot cleanly.
 */
void USART_DMA_TX_HANDLE(void)
{
    rt_interrupt_enter();

    if (USART_DMA_TX_GET_STATUS())
    {
        uint8_t done_idx;
        uint8_t next_idx;
        uint16_t next_len = 0U;

        USART_DMA_TX_CLR_STATUS();
        USART_DMA_TX_DIS();

        done_idx = cdc_uart_tx_idx;
        cdc_tx_len[done_idx] = 0U;
        next_idx = done_idx ^ 1U;
        cdc_uart_tx_idx = next_idx;

        if (!cdc_reconfig_req)
        {
            next_len = cdc_tx_len[next_idx];
        }

        if (next_len > 0U)
        {
            usart_send_bydma(cdc_tx_buf[next_idx], next_len);
        }
        else
        {
            cdc_uart_tx_busy = 0U;
        }

        rt_sem_release(&cdc_tx_sem);
    }

    rt_interrupt_leave();
}

/**
 * @brief CDC USB-to-USART TX worker thread (handles ping-pong TX DMA and safe line-coding reload).
 *
 * @param arg Unused thread argument.
 */
static void cdc_tx_thread(void *arg)
{
    (void)arg;

    while (1)
    {
        if (cdc_resume_req)
        {
            usb_cdc_resume_from_prog();
        }

        if (cdc_prog_suspended)
        {
            rt_sem_take(&cdc_tx_sem, RT_WAITING_FOREVER);
            continue;
        }

        if (cdc_reconfig_req)
        {
            struct cdc_line_coding lc;
            rt_base_t level;
            uint32_t wait_cnt = 0U;

            while (cdc_uart_tx_busy && (wait_cnt < 50U))
            {
                rt_thread_mdelay(1);
                wait_cnt++;
            }

            level = rt_hw_interrupt_disable();
            cdc_reconfig_active = 1U;
            rt_hw_interrupt_enable(level);

            usart_dma_stop();

            level = rt_hw_interrupt_disable();
            lc = cdc_pending_lc;
            cdc_tx_len[0] = 0U;
            cdc_tx_len[1] = 0U;
            cdc_uart_tx_busy = 0U;
            cdc_uart_tx_idx = cdc_usb_out_idx;
            cdc_rx_last_pos = 0U;
            cdc_rx_write_pos = 0U;
            cdc_rx_read_pos = 0U;
            cdc_rx_strip_parity =
                ((lc.bDataBits == 7U) && ((lc.bParityType == 1U) || (lc.bParityType == 2U))) ? 1U
                                                                                             : 0U;
            rt_hw_interrupt_enable(level);

            usart_param_config(lc.dwDTERate, lc.bDataBits, lc.bCharFormat, lc.bParityType);
            dma_param_config(cdc_rx_dma_buf, CDC_RX_BUF_SIZE);

            level = rt_hw_interrupt_disable();
            cdc_reconfig_active = 0U;
            cdc_reconfig_req = 0U;
            rt_hw_interrupt_enable(level);
        }

        if (!cdc_reconfig_req)
        {
            rt_base_t level = rt_hw_interrupt_disable();

            if (!cdc_uart_tx_busy && (cdc_tx_len[cdc_uart_tx_idx] > 0U))
            {
                uint8_t slot = cdc_uart_tx_idx;
                uint16_t len = cdc_tx_len[slot];

                cdc_uart_tx_busy = 1U;
                rt_hw_interrupt_enable(level);
                usart_send_bydma(cdc_tx_buf[slot], len);
            }
            else
            {
                rt_hw_interrupt_enable(level);
            }

            level = rt_hw_interrupt_disable();
            if (cdc_usb_connected && !cdc_usb_out_armed && (cdc_tx_len[cdc_usb_out_idx] == 0U))
            {
                uint8_t slot = cdc_usb_out_idx;

                cdc_usb_out_armed = 1U;
                rt_hw_interrupt_enable(level);
                if (usbd_ep_start_read(0, CDC_OUT_EP, cdc_tx_buf[slot], DAP_PACKET_SIZE) != 0)
                {
                    cdc_usb_out_armed = 0U;
                }
            }
            else
            {
                rt_hw_interrupt_enable(level);
            }
        }

        rt_sem_take(&cdc_tx_sem, RT_WAITING_FOREVER);
    }
}

/**
 * @brief CDC USART-to-USB RX worker thread (drains 2 KB circular DMA and streams over Bulk-IN).
 *
 * @param arg Unused thread argument.
 */
static void cdc_rx_thread(void *arg)
{
    (void)arg;

    while (1)
    {
        uint32_t avail;
        rt_base_t level;

        if (cdc_prog_suspended)
        {
            rt_sem_take(&cdc_rx_sem, RT_WAITING_FOREVER);
            continue;
        }

        cdc_rx_poll_dma();

        level = rt_hw_interrupt_disable();
        avail = cdc_rx_write_pos - cdc_rx_read_pos;
        if (!cdc_usb_connected)
        {
            cdc_rx_read_pos = cdc_rx_write_pos;
            rt_hw_interrupt_enable(level);
            rt_sem_take(&cdc_rx_sem, RT_WAITING_FOREVER);
            continue;
        }
        if (avail == 0U)
        {
            rt_hw_interrupt_enable(level);
            rt_sem_take(&cdc_rx_sem, RT_WAITING_FOREVER);
            continue;
        }
        else
        {
            uint32_t start_pos = cdc_rx_read_pos;
            uint32_t send_len = (avail > CDC_USB_IN_MAX_LEN) ? CDC_USB_IN_MAX_LEN : avail;
            uint32_t rpos = start_pos & CDC_RX_BUF_MASK;
            uint32_t first_part = CDC_RX_BUF_SIZE - rpos;
            int wr_ret;

            rt_hw_interrupt_enable(level);

            if (send_len <= first_part)
            {
                rt_memcpy(cdc_usb_in_buf, &cdc_rx_dma_buf[rpos], send_len);
            }
            else
            {
                rt_memcpy(cdc_usb_in_buf, &cdc_rx_dma_buf[rpos], first_part);
                rt_memcpy(&cdc_usb_in_buf[first_part], cdc_rx_dma_buf, send_len - first_part);
            }

            if (cdc_rx_strip_parity)
            {
                for (uint32_t i = 0U; i < send_len; i++)
                {
                    cdc_usb_in_buf[i] &= 0x7FU;
                }
            }

            level = rt_hw_interrupt_disable();
            if ((cdc_rx_write_pos - start_pos) <= CDC_RX_BUF_SIZE)
            {
                cdc_rx_read_pos = start_pos + send_len;
            }
            rt_hw_interrupt_enable(level);

            cdc_rx_poll_dma();

            level = rt_hw_interrupt_disable();
            cdc_usb_in_need_zlp =
                (((send_len % DAP_PACKET_SIZE) == 0U) && (cdc_rx_write_pos == cdc_rx_read_pos))
                    ? 1U
                    : 0U;
            rt_completion_init(&cdc_usb_in_comp);
            if (!cdc_usb_connected)
            {
                cdc_usb_in_need_zlp = 0U;
                cdc_usb_in_busy = 0U;
                rt_hw_interrupt_enable(level);
                continue;
            }
            cdc_usb_in_busy = 1U;
            app_led_activity();
            wr_ret = usbd_ep_start_write(0, CDC_IN_EP, cdc_usb_in_buf, send_len);
            if (wr_ret != 0)
            {
                cdc_usb_in_need_zlp = 0U;
                cdc_usb_in_busy = 0U;
            }
            rt_hw_interrupt_enable(level);

            if (wr_ret == 0)
            {
                while (cdc_usb_connected && cdc_usb_in_busy)
                {
                    if (rt_completion_wait(&cdc_usb_in_comp, rt_tick_from_millisecond(100)) ==
                        RT_EOK)
                    {
                        break;
                    }
                    cdc_rx_poll_dma();
                }
            }
            else
            {
                rt_thread_mdelay(1);
            }
        }
    }
}
#endif

#if (DAP_UART != 0)
/**
 * @brief USB CDC Bulk-OUT completion callback.
 *
 * @param busid  USB bus index.
 * @param ep     USB endpoint address.
 * @param nbytes Number of bytes received.
 */
static void usbd_cdc_acm_bulk_out(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    (void)ep;
#if CDC_BRIDGE_ENABLE
    uint8_t slot = cdc_usb_out_idx;

    if (cdc_prog_suspended)
    {
        if (cdc_usb_connected)
        {
            if (usbd_ep_start_read(busid, CDC_OUT_EP, cdc_tx_buf[slot], DAP_PACKET_SIZE) != 0)
            {
                cdc_usb_out_armed = 0U;
            }
        }
        else
        {
            cdc_usb_out_armed = 0U;
        }
        return;
    }

    if (nbytes == 0U)
    {
        if (cdc_usb_connected)
        {
            usbd_ep_start_read(busid, CDC_OUT_EP, cdc_tx_buf[slot], DAP_PACKET_SIZE);
        }
        else
        {
            cdc_usb_out_armed = 0U;
        }
        return;
    }

    cdc_tx_len[slot] = (uint16_t)nbytes;
    slot ^= 1U;
    cdc_usb_out_idx = slot;

    if (cdc_usb_connected && !cdc_reconfig_req && (cdc_tx_len[slot] == 0U))
    {
        if (usbd_ep_start_read(busid, CDC_OUT_EP, cdc_tx_buf[slot], DAP_PACKET_SIZE) != 0)
        {
            cdc_usb_out_armed = 0U;
        }
    }
    else
    {
        cdc_usb_out_armed = 0U;
    }

    rt_sem_release(&cdc_tx_sem);
#else
    (void)nbytes;
    usbd_ep_start_read(busid, CDC_OUT_EP, cdc_dummy_rx_buf, DAP_PACKET_SIZE);
#endif
}

/**
 * @brief USB CDC Bulk-IN completion callback.
 *
 * @param busid  USB bus index.
 * @param ep     USB endpoint address.
 * @param nbytes Number of bytes transmitted.
 */
static void usbd_cdc_acm_bulk_in(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    (void)ep;
    (void)nbytes;
#if CDC_BRIDGE_ENABLE
    if (cdc_usb_in_need_zlp && cdc_usb_connected)
    {
        cdc_usb_in_need_zlp = 0U;
        if (usbd_ep_start_write(busid, CDC_IN_EP, NULL, 0) == 0)
        {
            return;
        }
    }
    cdc_usb_in_need_zlp = 0U;
    cdc_usb_in_busy = 0U;
    rt_completion_done(&cdc_usb_in_comp);
#else
    (void)busid;
#endif
}

/**
 * @brief Handle USB stack events for CDC data endpoints (clear halt and set interface).
 *
 * @param busid USB bus index.
 * @param event USB event type.
 * @param arg   Event argument (endpoint address for CLEAR_HALT).
 */
static void usb_cdc_notify_handler(uint8_t busid, uint8_t event, void *arg)
{
    if (event == USBD_EVENT_EP_CLEAR_HALT)
    {
        uint8_t ep = (uint8_t)(uintptr_t)arg;

#if CDC_BRIDGE_ENABLE
        if (ep == CDC_IN_EP)
        {
            cdc_usb_in_abort_from_isr();
            rt_sem_release(&cdc_rx_sem);
        }
        else if (ep == CDC_OUT_EP)
        {
            uint8_t slot = cdc_usb_out_idx;

            cdc_usb_out_armed = 0U;
            if (cdc_usb_connected && !cdc_reconfig_req && (cdc_tx_len[slot] == 0U))
            {
                cdc_usb_out_armed = 1U;
                if (usbd_ep_start_read(busid, CDC_OUT_EP, cdc_tx_buf[slot], DAP_PACKET_SIZE) != 0)
                {
                    cdc_usb_out_armed = 0U;
                }
            }
            rt_sem_release(&cdc_tx_sem);
        }
#else
        if (ep == CDC_OUT_EP)
        {
            usbd_ep_start_read(busid, CDC_OUT_EP, cdc_dummy_rx_buf, DAP_PACKET_SIZE);
        }
#endif
    }
    else if (event == USBD_EVENT_SET_INTERFACE)
    {
#if CDC_BRIDGE_ENABLE
        uint8_t slot = cdc_usb_out_idx;

        cdc_usb_in_abort_from_isr();
        cdc_usb_out_armed = 0U;
        if (cdc_usb_connected && !cdc_reconfig_req && (cdc_tx_len[slot] == 0U))
        {
            cdc_usb_out_armed = 1U;
            if (usbd_ep_start_read(busid, CDC_OUT_EP, cdc_tx_buf[slot], DAP_PACKET_SIZE) != 0)
            {
                cdc_usb_out_armed = 0U;
            }
        }
        rt_sem_release(&cdc_tx_sem);
        rt_sem_release(&cdc_rx_sem);
#else
        usbd_ep_start_read(busid, CDC_OUT_EP, cdc_dummy_rx_buf, DAP_PACKET_SIZE);
#endif
    }
}
#endif

/**
 * @brief Register CDC ACM interfaces and bulk endpoints.
 *
 * @param busid USB bus index.
 */
void usb_cdc_register(uint8_t busid)
{
#if (DAP_UART != 0)
    usbd_add_interface(busid, usbd_cdc_acm_init_intf(busid, &cdc_ctrl_intf));
    usbd_add_interface(busid, usbd_cdc_acm_init_intf(busid, &cdc_data_intf));
    cdc_data_intf.notify_handler = usb_cdc_notify_handler;
    usbd_add_endpoint(busid, &cdc_out_ep);
    usbd_add_endpoint(busid, &cdc_in_ep);
#else
    (void)busid;
#endif
}

/**
 * @brief Create IPC objects and threads for the Release CDC bridge.
 */
void usb_cdc_thread_init(void)
{
#if CDC_BRIDGE_ENABLE
    rt_thread_t tid;

    cdc_tx_len[0] = 0U;
    cdc_tx_len[1] = 0U;
    cdc_usb_out_idx = 0U;
    cdc_uart_tx_idx = 0U;
    cdc_usb_out_armed = 0U;
    cdc_uart_tx_busy = 0U;
    cdc_reconfig_req = 0U;
    cdc_reconfig_active = 0U;
    cdc_usb_connected = 0U;
    cdc_prog_suspended = 0U;
    cdc_resume_req = 0U;
    cdc_pending_lc = g_cdc_lincoding;
    rt_sem_init(&cdc_tx_sem, "cdc_tx", 0, RT_IPC_FLAG_FIFO);

    cdc_rx_last_pos = 0U;
    cdc_rx_write_pos = 0U;
    cdc_rx_read_pos = 0U;
    cdc_rx_overrun = 0U;
    cdc_usb_in_need_zlp = 0U;
    cdc_usb_in_busy = 0U;
    cdc_rx_strip_parity = 0U;
    rt_sem_init(&cdc_rx_sem, "cdc_rx", 0, RT_IPC_FLAG_FIFO);
    rt_completion_init(&cdc_usb_in_comp);

    tid = rt_thread_create("cdc_tx", cdc_tx_thread, RT_NULL, 512, 4, 10);
    if (tid != RT_NULL)
    {
        rt_thread_startup(tid);
    }

    tid = rt_thread_create("cdc_rx", cdc_rx_thread, RT_NULL, 512, 3, 10);
    if (tid != RT_NULL)
    {
        rt_thread_startup(tid);
    }
#elif (DAP_UART != 0)
    cdc_prog_suspended = 0U;
#endif
}

/**
 * @brief Initialize USART GPIO, parameters, and DMA for Release CDC bridge.
 */
void usb_cdc_dma_init(void)
{
#if CDC_BRIDGE_ENABLE
    cdc_rx_strip_parity =
        ((g_cdc_lincoding.bDataBits == 7U) &&
         ((g_cdc_lincoding.bParityType == 1U) || (g_cdc_lincoding.bParityType == 2U)))
            ? 1U
            : 0U;
    usart_gpio_init();
    usart_trans_init();
    usart_param_config(g_cdc_lincoding.dwDTERate,
                       g_cdc_lincoding.bDataBits,
                       g_cdc_lincoding.bCharFormat,
                       g_cdc_lincoding.bParityType);
    dma_param_config(cdc_rx_dma_buf, CDC_RX_BUF_SIZE);
#endif
}

/**
 * @brief Start CDC Bulk-OUT endpoint once USB enters Configured state.
 */
void usb_cdc_transfer_start(void)
{
#if CDC_BRIDGE_ENABLE
    rt_base_t level = rt_hw_interrupt_disable();

    cdc_usb_connected = 1U;
    cdc_usb_in_need_zlp = 0U;
    cdc_usb_in_busy = 0U;
    cdc_usb_out_armed = 0U;
    if (cdc_tx_len[cdc_usb_out_idx] == 0U)
    {
        uint8_t slot = cdc_usb_out_idx;

        cdc_usb_out_armed = 1U;
        rt_hw_interrupt_enable(level);
        if (usbd_ep_start_read(0, CDC_OUT_EP, cdc_tx_buf[slot], DAP_PACKET_SIZE) != 0)
        {
            cdc_usb_out_armed = 0U;
        }
    }
    else
    {
        rt_hw_interrupt_enable(level);
    }
    rt_completion_done(&cdc_usb_in_comp);
    rt_sem_release(&cdc_tx_sem);
    rt_sem_release(&cdc_rx_sem);
#elif (DAP_UART != 0)
    usbd_ep_start_read(0, CDC_OUT_EP, cdc_dummy_rx_buf, DAP_PACKET_SIZE);
#endif
}

/**
 * @brief Reset CDC transfer flags on USB bus reset or disconnect.
 */
void usb_cdc_usb_reset(void)
{
#if CDC_BRIDGE_ENABLE
    rt_base_t level = rt_hw_interrupt_disable();

    cdc_usb_connected = 0U;
    cdc_usb_out_armed = 0U;
    cdc_usb_in_need_zlp = 0U;
    cdc_usb_in_busy = 0U;
    cdc_tx_len[0] = 0U;
    cdc_tx_len[1] = 0U;
    rt_hw_interrupt_enable(level);

    rt_completion_done(&cdc_usb_in_comp);
    rt_sem_release(&cdc_tx_sem);
    rt_sem_release(&cdc_rx_sem);
#endif
}

#if (DAP_UART != 0)
/**
 * @brief Handle CDC SET_LINE_CODING request by deferring UART reconfig to cdc_tx_thread.
 *
 * @param busid       USB bus index.
 * @param intf        USB interface number.
 * @param line_coding Requested serial parameters.
 */
void usbd_cdc_acm_set_line_coding(uint8_t busid, uint8_t intf, struct cdc_line_coding *line_coding)
{
    (void)busid;
    (void)intf;
    if (rt_memcmp(line_coding, (uint8_t *)&g_cdc_lincoding, sizeof(struct cdc_line_coding)) != 0)
    {
        rt_memcpy((uint8_t *)&g_cdc_lincoding, line_coding, sizeof(struct cdc_line_coding));
#if CDC_BRIDGE_ENABLE
        rt_memcpy((uint8_t *)&cdc_pending_lc, line_coding, sizeof(struct cdc_line_coding));
        cdc_reconfig_req = 1U;
        rt_sem_release(&cdc_tx_sem);
#endif
    }
}

/**
 * @brief Handle CDC GET_LINE_CODING request.
 *
 * @param busid       USB bus index.
 * @param intf        USB interface number.
 * @param line_coding Output serial parameters.
 */
void usbd_cdc_acm_get_line_coding(uint8_t busid, uint8_t intf, struct cdc_line_coding *line_coding)
{
    (void)busid;
    (void)intf;
    rt_memcpy(line_coding, (uint8_t *)&g_cdc_lincoding, sizeof(struct cdc_line_coding));
}

/**
 * @brief Handle CDC SEND_BREAK request.
 *
 * @param busid USB bus index.
 * @param intf  USB interface number.
 */
void usbd_cdc_acm_send_break(uint8_t busid, uint8_t intf)
{
    (void)busid;
    (void)intf;
#if CDC_BRIDGE_ENABLE
    if (!cdc_prog_suspended)
    {
        usart_send_break();
    }
#endif
}
#endif

/**
 * @brief Suspend CDC USART2/DMA bridge so programmer modes can read RX (PA3) safely.
 */
void usb_cdc_suspend_for_prog(void)
{
#if CDC_BRIDGE_ENABLE
    rt_base_t level;
    uint32_t wait_cnt = 0U;

    if (cdc_prog_suspended != 0U)
    {
        PERIPHERAL_GPIO_USART_RX_RCC_EN();
        USART_RX_TO_FIN();
        return;
    }

    cdc_resume_req = 0U;
    cdc_prog_suspended = 1U;

    while (cdc_uart_tx_busy && (wait_cnt < 20U))
    {
        rt_thread_mdelay(1);
        wait_cnt++;
    }

    usart_dma_stop();

    level = rt_hw_interrupt_disable();
    cdc_tx_len[0] = 0U;
    cdc_tx_len[1] = 0U;
    cdc_uart_tx_busy = 0U;
    cdc_uart_tx_idx = cdc_usb_out_idx;
    cdc_rx_last_pos = 0U;
    cdc_rx_write_pos = 0U;
    cdc_rx_read_pos = 0U;
    rt_hw_interrupt_enable(level);

    PERIPHERAL_GPIO_USART_RX_RCC_EN();
    USART_RX_TO_FIN();
#elif (DAP_UART != 0)
    if (cdc_prog_suspended == 0U)
    {
        cdc_prog_suspended = 1U;
        USART_BASE->CTLR1 &= ~(USART_CTLR1_RE | USART_CTLR1_RXNEIE);
        (void)USART_BASE->STATR;
        (void)USART_BASE->DATAR;
    }
    PERIPHERAL_GPIO_USART_RX_RCC_EN();
    USART_RX_TO_FIN();
#endif
}

/**
 * @brief Resume CDC USART2/DMA bridge after exiting programmer mode.
 */
void usb_cdc_resume_from_prog(void)
{
#if CDC_BRIDGE_ENABLE
    rt_base_t level;

    if (cdc_prog_suspended == 0U)
    {
        return;
    }

    level = rt_hw_interrupt_disable();
    cdc_tx_len[0] = 0U;
    cdc_tx_len[1] = 0U;
    cdc_uart_tx_busy = 0U;
    cdc_uart_tx_idx = cdc_usb_out_idx;
    cdc_rx_last_pos = 0U;
    cdc_rx_write_pos = 0U;
    cdc_rx_read_pos = 0U;
    cdc_reconfig_req = 0U;
    rt_hw_interrupt_enable(level);

    usb_cdc_dma_init();

    cdc_resume_req = 0U;
    cdc_prog_suspended = 0U;
    rt_sem_release(&cdc_tx_sem);
    rt_sem_release(&cdc_rx_sem);
#elif (DAP_UART != 0)
    if (cdc_prog_suspended != 0U)
    {
        PERIPHERAL_GPIO_USART_RX_RCC_EN();
        USART_RX_TO_FIN();
        (void)USART_BASE->STATR;
        (void)USART_BASE->DATAR;
        USART_BASE->CTLR1 |= USART_CTLR1_RE | USART_CTLR1_RXNEIE | USART_CTLR1_UE;
        cdc_prog_suspended = 0U;
    }
#endif
}

/**
 * @brief Schedule CDC bridge restoration safely from USB reset ISR.
 */
void usb_cdc_request_resume_from_isr(void)
{
#if CDC_BRIDGE_ENABLE
    if (cdc_prog_suspended != 0U)
    {
        cdc_resume_req = 1U;
        rt_sem_release(&cdc_tx_sem);
    }
#elif (DAP_UART != 0)
    if (cdc_prog_suspended != 0U)
    {
        PERIPHERAL_GPIO_USART_RX_RCC_EN();
        USART_RX_TO_FIN();
        (void)USART_BASE->STATR;
        (void)USART_BASE->DATAR;
        USART_BASE->CTLR1 |= USART_CTLR1_RE | USART_CTLR1_RXNEIE | USART_CTLR1_UE;
        cdc_prog_suspended = 0U;
    }
#endif
}
