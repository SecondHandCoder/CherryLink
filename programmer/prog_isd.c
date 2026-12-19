/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-12-11     SecondHandCoder       first version.
 */

#include "prog_isd.h"

#if (DAP_PROG != 0)

#include <rtthread.h>
#include "app_led.h"
#include "ch32f205_prog_bus.h"
#include "ch32f205_time.h"
#include "ch32f20x.h"
#include "prog_main.h"
#include "usb_dap.h"

#define ISD_CMD_READ_STATUS    0x40U
#define ISD_CMD_READ_INT       0x46U
#define ISD_STATUS_INT_MASK    0x20U
#define ISD_USB_TIMEOUT_MS     5000U
#define ISD_DEFAULT_DELAY_US   24U
#define ISD_DEFAULT_RD_DELAY   2U
#define ISD_DEFAULT_TIMEOUT_MS 100U

/**
 * @brief Send 13-byte ISD2360 stream completion packet over Bulk-IN.
 *
 * @param sub_cmd    Streaming sub-command ID.
 * @param status     Final programmer status code.
 * @param bytes_done Total payload bytes transferred.
 * @param crc32      Final IEEE 802.3 CRC32 value.
 * @param isd_status Last observed ISD2360 Device Status byte.
 * @param isd_int    ISD2360 Interrupt Status byte (captured on error or 0).
 */
static void isd_send_stream_end(uint8_t sub_cmd,
                                uint8_t status,
                                uint32_t bytes_done,
                                uint32_t crc32,
                                uint8_t isd_status,
                                uint8_t isd_int)
{
    uint8_t *pkt = prog_get_buf(0U);
    static uint8_t fallback_pkt[16] __ALIGNED(4);
    uint8_t *buf = (pkt != RT_NULL) ? pkt : fallback_pkt;

    buf[0] = PROG_CMD_VENDOR_ID;
    buf[1] = sub_cmd;
    buf[2] = status;
    __UNALIGNED_UINT32_WRITE(buf + 3, bytes_done);
    __UNALIGNED_UINT32_WRITE(buf + 7, crc32);
    buf[11] = isd_status;
    buf[12] = isd_int;

    (void)usb_dap_stream_write(buf, 13U, 0U, 1000U);
    usb_dap_stream_finish();
}

/**
 * @brief Wait until ISD2360 RDY/BSYB pin (CN1 RX / PA3) reads high.
 *
 * @param timeout_ms Maximum wait time in milliseconds.
 *
 * @return PROG_STATUS_OK, PROG_STATUS_ERR_TIMEOUT, or PROG_STATUS_ERR_ABORT.
 */
static uint8_t isd_wait_rdy_high(uint32_t timeout_ms)
{
    uint32_t start_ticks;
    uint32_t spin_cycles;
    rt_tick_t start_tick;
    rt_tick_t limit_ticks;

    if (prog_bus_isd_rdy_read() != 0U)
    {
        return PROG_STATUS_OK;
    }

    start_ticks = dap_get_cur_tick();
    spin_cycles = 144U * 200U; /* 200 us fast spin before yielding */
    while ((uint32_t)(dap_get_cur_tick() - start_ticks) < spin_cycles)
    {
        if (prog_bus_isd_rdy_read() != 0U)
        {
            return PROG_STATUS_OK;
        }
        if (prog_is_aborted() != 0U)
        {
            return PROG_STATUS_ERR_ABORT;
        }
    }

    start_tick = rt_tick_get();
    limit_ticks = rt_tick_from_millisecond(timeout_ms);
    while (1)
    {
        rt_thread_mdelay(1);
        if (prog_is_aborted() != 0U)
        {
            return PROG_STATUS_ERR_ABORT;
        }
        if (prog_bus_isd_rdy_read() != 0U)
        {
            return PROG_STATUS_OK;
        }
        if ((rt_tick_get() - start_tick) >= limit_ticks)
        {
            return PROG_STATUS_ERR_TIMEOUT;
        }
    }
}

/**
 * @brief Issue READ_INT (0x46) to retrieve and clear latched ISD2360 error flags.
 *
 * @param isd_status Output Device Status byte.
 * @param isd_int    Output Interrupt Status byte.
 */
static void isd_read_int_regs(uint8_t *isd_status, uint8_t *isd_int)
{
    uint8_t st;
    uint8_t intr;

    prog_bus_spi_cs(1U);
    st = prog_bus_spi_xfer_byte(ISD_CMD_READ_INT);
    intr = prog_bus_spi_xfer_byte(0x00U);
    prog_bus_spi_cs(0U);

    if (isd_status != RT_NULL)
    {
        *isd_status = st;
    }
    if (isd_int != RT_NULL)
    {
        *isd_int = intr;
    }
}

/**
 * @brief Clock out address bytes (big-endian) and return last sampled MISO status byte.
 *
 * @param addr       Memory address.
 * @param addr_bytes Number of address bytes (0..4).
 *
 * @return Last MISO byte received during address phase.
 */
static uint8_t isd_send_addr(uint32_t addr, uint8_t addr_bytes)
{
    uint8_t rx = 0U;

    for (int8_t i = (int8_t)(addr_bytes - 1U); i >= 0; i--)
    {
        rx = prog_bus_spi_xfer_byte((uint8_t)((addr >> ((uint8_t)i * 8U)) & 0xFFU));
    }

    return rx;
}

/**
 * @brief Handle full-duplex SPI Mode 3 transfer for arbitrary ISD2360 commands.
 */
static uint32_t isd_cmd_xfer(const uint8_t *req, uint8_t *resp, uint16_t max_resp_len)
{
    uint8_t flags = req[1];
    uint16_t len = __UNALIGNED_UINT16_READ(req + 2);

    if ((len == 0U) || (len > 496U) || ((uint32_t)len + 5U > max_resp_len))
    {
        resp[0] = PROG_SUB_ISD_XFER;
        resp[1] = PROG_STATUS_ERR_PARAM;
        resp[2] = prog_bus_isd_rdy_read();
        __UNALIGNED_UINT16_WRITE(resp + 3, 0U);
        return ((uint32_t)5U << 16) | 4U;
    }

    if ((flags & PROG_ISD_FLAG_WAIT_RDY) != 0U)
    {
        uint8_t wait_st = isd_wait_rdy_high(50U);

        if (wait_st != PROG_STATUS_OK)
        {
            resp[0] = PROG_SUB_ISD_XFER;
            resp[1] = wait_st;
            resp[2] = prog_bus_isd_rdy_read();
            __UNALIGNED_UINT16_WRITE(resp + 3, 0U);
            return ((uint32_t)5U << 16) | (uint32_t)(4U + len);
        }
    }

    prog_bus_spi_cs(1U);
    if (prog_bus_spi_xfer(req + 4, resp + 5, len) != 0)
    {
        prog_bus_spi_cs(0U);
        resp[0] = PROG_SUB_ISD_XFER;
        resp[1] = PROG_STATUS_ERR_TIMEOUT;
        resp[2] = prog_bus_isd_rdy_read();
        __UNALIGNED_UINT16_WRITE(resp + 3, 0U);
        return ((uint32_t)5U << 16) | (uint32_t)(4U + len);
    }

    if ((flags & PROG_ISD_FLAG_KEEP_CS) == 0U)
    {
        prog_bus_spi_cs(0U);
    }

    resp[0] = PROG_SUB_ISD_XFER;
    resp[1] = PROG_STATUS_OK;
    resp[2] = prog_bus_isd_rdy_read();
    __UNALIGNED_UINT16_WRITE(resp + 3, len);
    return ((uint32_t)(5U + len) << 16) | (uint32_t)(4U + len);
}

/**
 * @brief Handle streaming ISD2360 Flash read over ping-pong 2x2 KB Bulk-IN buffers.
 */
static uint32_t isd_cmd_read_stream(const uint8_t *req)
{
    uint8_t opcode = req[1];
    uint8_t addr_bytes = req[2];
    uint8_t flags = req[3];
    uint16_t addr_delay_us = __UNALIGNED_UINT16_READ(req + 4);
    uint16_t timeout_ms = __UNALIGNED_UINT16_READ(req + 6);
    uint32_t addr = __UNALIGNED_UINT32_READ(req + 8);
    uint32_t total_len = __UNALIGNED_UINT32_READ(req + 12);
    uint8_t *buf0 = prog_get_buf(0U);
    uint8_t *buf1 = prog_get_buf(1U);
    uint32_t crc = prog_crc32_init();
    uint32_t remaining;
    uint32_t bytes_done = 0U;
    uint8_t status = PROG_STATUS_OK;
    uint8_t isd_status = 0U;
    uint8_t isd_int = 0U;
    uint8_t cur = 0U;
    uint32_t next_chunk = 0U;
    uint8_t in_flight = 0U;

    if ((buf0 == RT_NULL) || (buf1 == RT_NULL))
    {
        isd_send_stream_end(PROG_SUB_ISD_READ_STREAM, PROG_STATUS_ERR_STATE, 0U, 0U, 0U, 0U);
        return PROG_STREAM_HANDLED;
    }
    if ((total_len == 0U) || (addr_bytes > 4U))
    {
        isd_send_stream_end(PROG_SUB_ISD_READ_STREAM, PROG_STATUS_ERR_PARAM, 0U, 0U, 0U, 0U);
        return PROG_STREAM_HANDLED;
    }
    if (timeout_ms == 0U)
    {
        timeout_ms = ISD_DEFAULT_TIMEOUT_MS;
    }
    if (((flags & PROG_ISD_FLAG_FLOW_DELAY) != 0U) && (addr_delay_us == 0U))
    {
        addr_delay_us = ISD_DEFAULT_RD_DELAY;
    }

    /* Send READY packet */
    buf0[0] = PROG_CMD_VENDOR_ID;
    buf0[1] = PROG_SUB_ISD_READ_STREAM;
    buf0[2] = PROG_STATUS_OK;
    __UNALIGNED_UINT16_WRITE(buf0 + 3, PROG_STREAM_CHUNK_SIZE);
    if (usb_dap_stream_write(buf0, 5U, 0U, ISD_USB_TIMEOUT_MS) != 0)
    {
        usb_dap_stream_finish();
        return PROG_STREAM_HANDLED;
    }

    prog_bus_spi_cs(1U);
    isd_status = prog_bus_spi_xfer_byte(opcode);
    if (addr_bytes > 0U)
    {
        isd_status = isd_send_addr(addr, addr_bytes);
    }
    if (addr_delay_us > 0U)
    {
        rt_hw_us_delay(addr_delay_us);
    }

    remaining = total_len;
    while (remaining > 0U)
    {
        uint32_t chunk = (remaining > PROG_STREAM_CHUNK_SIZE) ? PROG_STREAM_CHUNK_SIZE : remaining;
        uint8_t *cur_buf = (cur == 0U) ? buf0 : buf1;
        uint8_t send_zlp;

        app_led_activity();

        if (prog_is_aborted() != 0U)
        {
            status = PROG_STATUS_ERR_ABORT;
            break;
        }

        if ((flags & PROG_ISD_FLAG_WAIT_RDY) != 0U)
        {
            for (uint32_t i = 0U; i < chunk; i++)
            {
                status = isd_wait_rdy_high(timeout_ms);
                if (status != PROG_STATUS_OK)
                {
                    break;
                }
                cur_buf[i] = prog_bus_spi_xfer_byte(0x00U);
            }
            if (status != PROG_STATUS_OK)
            {
                break;
            }
        }
        else if (prog_bus_spi_xfer(RT_NULL, cur_buf, chunk) != 0)
        {
            status = PROG_STATUS_ERR_TIMEOUT;
            break;
        }

        crc = prog_crc32_update(crc, cur_buf, chunk);

        if (in_flight != 0U)
        {
            if (usb_dap_stream_write_wait(ISD_USB_TIMEOUT_MS) != 0)
            {
                in_flight = 0U;
                status = PROG_STATUS_ERR_USB;
                break;
            }
            bytes_done += next_chunk;
            in_flight = 0U;
        }

        remaining -= chunk;
        send_zlp = ((remaining == 0U) && ((total_len % DAP_PACKET_SIZE) == 0U)) ? 1U : 0U;
        if (usb_dap_stream_write_start(cur_buf, chunk, send_zlp) != 0)
        {
            status = PROG_STATUS_ERR_USB;
            break;
        }
        next_chunk = chunk;
        in_flight = 1U;
        cur ^= 1U;
    }

    prog_bus_spi_cs(0U);

    if (in_flight != 0U)
    {
        if (usb_dap_stream_write_wait(ISD_USB_TIMEOUT_MS) == 0)
        {
            bytes_done += next_chunk;
        }
        else if (status == PROG_STATUS_OK)
        {
            status = PROG_STATUS_ERR_USB;
        }
    }

    crc = prog_crc32_final(crc);
    isd_send_stream_end(PROG_SUB_ISD_READ_STREAM, status, bytes_done, crc, isd_status, isd_int);
    return PROG_STREAM_HANDLED;
}

/**
 * @brief Handle streaming ISD2360 DIG_WRITE over ping-pong 2x2 KB Bulk-OUT buffers.
 */
static uint32_t isd_cmd_write_stream(const uint8_t *req)
{
    uint8_t opcode = req[1];
    uint8_t addr_bytes = req[2];
    uint8_t flags = req[3];
    uint16_t byte_delay_us = __UNALIGNED_UINT16_READ(req + 4);
    uint16_t timeout_ms = __UNALIGNED_UINT16_READ(req + 6);
    uint32_t addr = __UNALIGNED_UINT32_READ(req + 8);
    uint32_t total_len = __UNALIGNED_UINT32_READ(req + 12);
    uint8_t *buf0 = prog_get_buf(0U);
    uint8_t *buf1 = prog_get_buf(1U);
    uint32_t crc = prog_crc32_init();
    uint32_t rx_rem;
    uint32_t bytes_done = 0U;
    uint8_t status = PROG_STATUS_OK;
    uint8_t isd_status = 0U;
    uint8_t isd_int = 0U;
    uint8_t cur = 0U;
    uint32_t cur_len = 0U;
    uint32_t next_expected = 0U;
    uint8_t next_armed = 0U;
    uint8_t use_delay = ((flags & PROG_ISD_FLAG_FLOW_DELAY) != 0U) ? 1U : 0U;
    uint8_t check_int = ((flags & PROG_ISD_FLAG_CHECK_MISO_INT) != 0U) ? 1U : 0U;

    if ((buf0 == RT_NULL) || (buf1 == RT_NULL))
    {
        isd_send_stream_end(PROG_SUB_ISD_WRITE_STREAM, PROG_STATUS_ERR_STATE, 0U, 0U, 0U, 0U);
        return PROG_STREAM_HANDLED;
    }
    if ((total_len == 0U) || (addr_bytes < 2U) || (addr_bytes > 4U))
    {
        isd_send_stream_end(PROG_SUB_ISD_WRITE_STREAM, PROG_STATUS_ERR_PARAM, 0U, 0U, 0U, 0U);
        return PROG_STREAM_HANDLED;
    }
    if (timeout_ms == 0U)
    {
        timeout_ms = ISD_DEFAULT_TIMEOUT_MS;
    }
    if ((use_delay != 0U) && (byte_delay_us == 0U))
    {
        byte_delay_us = ISD_DEFAULT_DELAY_US;
    }

    /* Pre-arm first Bulk-OUT chunk before sending READY so host cannot race ahead */
    rx_rem = total_len;
    next_expected = (rx_rem > PROG_STREAM_CHUNK_SIZE) ? PROG_STREAM_CHUNK_SIZE : rx_rem;
    if (usb_dap_stream_read_start(buf0, next_expected) != 0)
    {
        isd_send_stream_end(PROG_SUB_ISD_WRITE_STREAM, PROG_STATUS_ERR_USB, 0U, 0U, 0U, 0U);
        return PROG_STREAM_HANDLED;
    }

    /* Send READY packet */
    buf1[0] = PROG_CMD_VENDOR_ID;
    buf1[1] = PROG_SUB_ISD_WRITE_STREAM;
    buf1[2] = PROG_STATUS_OK;
    __UNALIGNED_UINT16_WRITE(buf1 + 3, PROG_STREAM_CHUNK_SIZE);
    if (usb_dap_stream_write(buf1, 5U, 0U, ISD_USB_TIMEOUT_MS) != 0)
    {
        usb_dap_stream_finish();
        return PROG_STREAM_HANDLED;
    }

    if ((usb_dap_stream_read_wait(&cur_len, ISD_USB_TIMEOUT_MS) != 0) ||
        (cur_len != next_expected))
    {
        status = (prog_is_aborted() != 0U) ? PROG_STATUS_ERR_ABORT : PROG_STATUS_ERR_USB;
        crc = prog_crc32_final(crc);
        isd_send_stream_end(PROG_SUB_ISD_WRITE_STREAM, status, 0U, crc, 0U, 0U);
        return PROG_STREAM_HANDLED;
    }
    rx_rem -= cur_len;

    prog_bus_spi_cs(1U);
    if (use_delay == 0U)
    {
        dap_delay_cycles(32U);
        status = isd_wait_rdy_high(timeout_ms);
    }
    if (status == PROG_STATUS_OK)
    {
        isd_status = prog_bus_spi_xfer_byte(opcode);
        for (int8_t a = (int8_t)(addr_bytes - 1U); a >= 0; a--)
        {
            if (use_delay == 0U)
            {
                dap_delay_cycles(32U);
                status = isd_wait_rdy_high(timeout_ms);
                if (status != PROG_STATUS_OK)
                {
                    break;
                }
            }
            isd_status = prog_bus_spi_xfer_byte((uint8_t)((addr >> ((uint8_t)a * 8U)) & 0xFFU));
        }
    }

    while ((status == PROG_STATUS_OK) && (cur_len > 0U))
    {
        uint8_t *cur_buf = (cur == 0U) ? buf0 : buf1;
        uint32_t written = 0U;

        app_led_activity();

        next_armed = 0U;
        if (rx_rem > 0U)
        {
            uint8_t *next_buf = (cur == 0U) ? buf1 : buf0;

            next_expected = (rx_rem > PROG_STREAM_CHUNK_SIZE) ? PROG_STREAM_CHUNK_SIZE : rx_rem;
            if (usb_dap_stream_read_start(next_buf, next_expected) != 0)
            {
                status = PROG_STATUS_ERR_USB;
                break;
            }
            next_armed = 1U;
        }

        for (uint32_t i = 0U; i < cur_len; i++)
        {
            uint8_t rx_byte;

            if (prog_is_aborted() != 0U)
            {
                status = PROG_STATUS_ERR_ABORT;
                break;
            }

            if (use_delay == 0U)
            {
                dap_delay_cycles(32U);
                status = isd_wait_rdy_high(timeout_ms);
                if (status != PROG_STATUS_OK)
                {
                    break;
                }
            }

            rx_byte = prog_bus_spi_xfer_byte(cur_buf[i]);
            written++;
            isd_status = rx_byte;

            if ((check_int != 0U) && ((rx_byte & ISD_STATUS_INT_MASK) != 0U))
            {
                status = PROG_STATUS_ERR_CHIP;
                break;
            }

            if (use_delay != 0U)
            {
                rt_hw_us_delay(byte_delay_us);
            }
        }

        if (written > 0U)
        {
            crc = prog_crc32_update(crc, cur_buf, written);
            bytes_done += written;
        }

        if ((status != PROG_STATUS_OK) || (next_armed == 0U))
        {
            break;
        }

        next_armed = 0U;
        if ((usb_dap_stream_read_wait(&cur_len, ISD_USB_TIMEOUT_MS) != 0) ||
            (cur_len != next_expected))
        {
            status = (prog_is_aborted() != 0U) ? PROG_STATUS_ERR_ABORT : PROG_STATUS_ERR_USB;
            break;
        }
        rx_rem -= cur_len;
        cur ^= 1U;
    }

    prog_bus_spi_cs(0U);

    if ((status == PROG_STATUS_ERR_CHIP) || (status == PROG_STATUS_ERR_TIMEOUT))
    {
        isd_read_int_regs(&isd_status, &isd_int);
    }

    /* Drain any remaining Bulk-OUT payload so host finishes bulkWrite and reads endPkt */
    if ((status != PROG_STATUS_ERR_USB) && (status != PROG_STATUS_ERR_ABORT) &&
        (prog_is_aborted() == 0U))
    {
        if (next_armed != 0U)
        {
            uint32_t armed_len = 0U;

            next_armed = 0U;
            if ((usb_dap_stream_read_wait(&armed_len, ISD_USB_TIMEOUT_MS) == 0) &&
                (armed_len == next_expected))
            {
                rx_rem -= armed_len;
            }
            else
            {
                rx_rem = 0U;
            }
        }

        while ((rx_rem > 0U) && (prog_is_aborted() == 0U))
        {
            uint32_t want = (rx_rem > PROG_STREAM_CHUNK_SIZE) ? PROG_STREAM_CHUNK_SIZE : rx_rem;
            uint32_t drain_len = 0U;

            if ((usb_dap_stream_read(buf0, want, &drain_len, ISD_USB_TIMEOUT_MS) != 0) ||
                (drain_len != want))
            {
                break;
            }
            rx_rem -= drain_len;
        }
    }

    crc = prog_crc32_final(crc);
    isd_send_stream_end(PROG_SUB_ISD_WRITE_STREAM, status, bytes_done, crc, isd_status, isd_int);
    return PROG_STREAM_HANDLED;
}

/**
 * @brief Compute IEEE 802.3 CRC32 directly on-chip for ISD2360 verification.
 */
static uint32_t isd_cmd_crc32(const uint8_t *req, uint8_t *resp)
{
    uint8_t opcode = req[1];
    uint8_t addr_bytes = req[2];
    uint8_t flags = req[3];
    uint16_t addr_delay_us = __UNALIGNED_UINT16_READ(req + 4);
    uint16_t timeout_ms = __UNALIGNED_UINT16_READ(req + 6);
    uint32_t addr = __UNALIGNED_UINT32_READ(req + 8);
    uint32_t total_len = __UNALIGNED_UINT32_READ(req + 12);
    uint8_t *buf = prog_get_buf(0U);
    uint32_t crc = prog_crc32_init();
    uint32_t remaining = total_len;
    uint32_t iter = 0U;
    uint8_t status = PROG_STATUS_OK;
    uint8_t isd_status = 0U;

    if (buf == RT_NULL)
    {
        resp[0] = PROG_SUB_ISD_CRC32;
        resp[1] = PROG_STATUS_ERR_STATE;
        __UNALIGNED_UINT32_WRITE(resp + 2, 0U);
        resp[6] = 0U;
        return ((uint32_t)7U << 16) | 16U;
    }
    if ((total_len == 0U) || (addr_bytes > 4U))
    {
        resp[0] = PROG_SUB_ISD_CRC32;
        resp[1] = PROG_STATUS_ERR_PARAM;
        __UNALIGNED_UINT32_WRITE(resp + 2, 0U);
        resp[6] = 0U;
        return ((uint32_t)7U << 16) | 16U;
    }
    if (timeout_ms == 0U)
    {
        timeout_ms = ISD_DEFAULT_TIMEOUT_MS;
    }
    if (((flags & PROG_ISD_FLAG_FLOW_DELAY) != 0U) && (addr_delay_us == 0U))
    {
        addr_delay_us = ISD_DEFAULT_RD_DELAY;
    }

    prog_bus_spi_cs(1U);
    isd_status = prog_bus_spi_xfer_byte(opcode);
    if (addr_bytes > 0U)
    {
        isd_status = isd_send_addr(addr, addr_bytes);
    }
    if (addr_delay_us > 0U)
    {
        rt_hw_us_delay(addr_delay_us);
    }

    while (remaining > 0U)
    {
        uint32_t chunk = (remaining > PROG_STREAM_CHUNK_SIZE) ? PROG_STREAM_CHUNK_SIZE : remaining;

        app_led_activity();

        if (prog_is_aborted() != 0U)
        {
            status = PROG_STATUS_ERR_ABORT;
            break;
        }

        if ((flags & PROG_ISD_FLAG_WAIT_RDY) != 0U)
        {
            for (uint32_t i = 0U; i < chunk; i++)
            {
                status = isd_wait_rdy_high(timeout_ms);
                if (status != PROG_STATUS_OK)
                {
                    break;
                }
                buf[i] = prog_bus_spi_xfer_byte(0x00U);
            }
            if (status != PROG_STATUS_OK)
            {
                break;
            }
        }
        else if (prog_bus_spi_xfer(RT_NULL, buf, chunk) != 0)
        {
            status = PROG_STATUS_ERR_TIMEOUT;
            break;
        }

        crc = prog_crc32_update(crc, buf, chunk);
        remaining -= chunk;
        iter++;
        if ((iter & 0x1FU) == 0U)
        {
            rt_thread_yield();
        }
    }

    prog_bus_spi_cs(0U);
    crc = prog_crc32_final(crc);

    resp[0] = PROG_SUB_ISD_CRC32;
    resp[1] = status;
    __UNALIGNED_UINT32_WRITE(resp + 2, crc);
    resp[6] = isd_status;
    return ((uint32_t)7U << 16) | 16U;
}

/**
 * @brief Poll ISD2360 READ_STATUS (0x40) on firmware side until (status & mask) == expect.
 */
static uint32_t isd_cmd_wait_status(const uint8_t *req, uint8_t *resp)
{
    uint8_t poll_cmd = req[1];
    uint8_t mask = req[2];
    uint8_t expect = req[3];
    uint32_t timeout_ms = __UNALIGNED_UINT32_READ(req + 4);
    rt_tick_t start;
    rt_tick_t limit;
    uint8_t status = PROG_STATUS_OK;
    uint8_t isd_st = 0U;

    if (poll_cmd == 0U)
    {
        poll_cmd = ISD_CMD_READ_STATUS;
    }
    if (timeout_ms == 0U)
    {
        timeout_ms = ISD_USB_TIMEOUT_MS;
    }

    for (uint32_t i = 0U; i < 16U; i++)
    {
        prog_bus_spi_cs(1U);
        isd_st = prog_bus_spi_xfer_byte(poll_cmd);
        (void)prog_bus_spi_xfer_byte(0x00U);
        prog_bus_spi_cs(0U);

        if ((isd_st & mask) == (expect & mask))
        {
            goto out;
        }
        if (prog_is_aborted() != 0U)
        {
            status = PROG_STATUS_ERR_ABORT;
            goto out;
        }
    }

    start = rt_tick_get();
    limit = rt_tick_from_millisecond(timeout_ms);
    while (1)
    {
        app_led_activity();
        rt_thread_mdelay(1);
        if (prog_is_aborted() != 0U)
        {
            status = PROG_STATUS_ERR_ABORT;
            break;
        }

        prog_bus_spi_cs(1U);
        isd_st = prog_bus_spi_xfer_byte(poll_cmd);
        (void)prog_bus_spi_xfer_byte(0x00U);
        prog_bus_spi_cs(0U);

        if ((isd_st & mask) == (expect & mask))
        {
            status = PROG_STATUS_OK;
            break;
        }
        if ((rt_tick_get() - start) >= limit)
        {
            status = PROG_STATUS_ERR_TIMEOUT;
            break;
        }
    }

out:
    resp[0] = PROG_SUB_ISD_WAIT_STATUS;
    resp[1] = status;
    resp[2] = isd_st;
    return ((uint32_t)3U << 16) | 8U;
}

/**
 * @brief Dispatch ISD2360 voice IC programmer sub-commands.
 *
 * @param sub_cmd      ISD2360 sub-command ID (0x30..0x34).
 * @param req          Pointer to Vendor2 request payload starting at sub_cmd.
 * @param resp         Pointer to Vendor2 response buffer starting at sub_cmd.
 * @param max_resp_len Maximum writable bytes in resp.
 *
 * @return Packed ((resp_len << 16) | req_len) or PROG_STREAM_HANDLED.
 */
uint32_t prog_isd_handle(uint8_t sub_cmd,
                         const uint8_t *req,
                         uint8_t *resp,
                         uint16_t max_resp_len)
{
    switch (sub_cmd)
    {
        case PROG_SUB_ISD_XFER:
            return isd_cmd_xfer(req, resp, max_resp_len);
        case PROG_SUB_ISD_READ_STREAM:
            return isd_cmd_read_stream(req);
        case PROG_SUB_ISD_WRITE_STREAM:
            return isd_cmd_write_stream(req);
        case PROG_SUB_ISD_CRC32:
            return isd_cmd_crc32(req, resp);
        case PROG_SUB_ISD_WAIT_STATUS:
            return isd_cmd_wait_status(req, resp);
        default:
            resp[0] = sub_cmd;
            resp[1] = PROG_STATUS_ERR_UNSUP;
            return ((uint32_t)2U << 16) | 1U;
    }
}

#endif /* DAP_PROG != 0 */
