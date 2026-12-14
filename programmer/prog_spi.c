/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-11-29     SecondHandCoder       first version.
 */

#include "prog_spi.h"

#if (DAP_PROG != 0)

#include <rtthread.h>
#include "app_led.h"
#include "ch32f205_dap_config.h"
#include "ch32f205_prog_bus.h"
#include "ch32f20x.h"
#include "prog_main.h"
#include "usb_dap.h"

#define SPI_CMD_WREN      0x06U
#define SPI_CMD_RDSR      0x05U
#define SPI_SR_WIP_MASK   0x01U
#define SPI_USB_TIMEOUT_MS 5000U

/**
 * @brief Clock out address bytes (big-endian on SPI wire, 2/3/4 bytes).
 *
 * @param addr       Memory address.
 * @param addr_bytes Number of address bytes (0, 2, 3, or 4).
 */
static void spi_send_addr(uint32_t addr, uint8_t addr_bytes)
{
    for (int8_t i = (int8_t)(addr_bytes - 1U); i >= 0; i--)
    {
        (void)prog_bus_spi_xfer_byte((uint8_t)((addr >> ((uint8_t)i * 8U)) & 0xFFU));
    }
}

/**
 * @brief Send Write Enable (0x06) command.
 */
static void spi_write_enable(void)
{
    prog_bus_spi_cs(1U);
    (void)prog_bus_spi_xfer_byte(SPI_CMD_WREN);
    prog_bus_spi_cs(0U);
}

/**
 * @brief Poll SPI status register WIP bit until ready or timeout/abort.
 *
 * @param timeout_ms Maximum wait time in milliseconds.
 *
 * @return PROG_STATUS_OK, PROG_STATUS_ERR_TIMEOUT, or PROG_STATUS_ERR_ABORT.
 */
static uint8_t spi_wait_wip(uint32_t timeout_ms)
{
    rt_tick_t start = rt_tick_get();
    rt_tick_t limit = rt_tick_from_millisecond(timeout_ms);
    uint8_t sr;

    /* Fast initial poll (~tens of microseconds) for high-speed byte/page programming */
    for (uint32_t i = 0U; i < 32U; i++)
    {
        prog_bus_spi_cs(1U);
        (void)prog_bus_spi_xfer_byte(SPI_CMD_RDSR);
        sr = prog_bus_spi_xfer_byte(0xFFU);
        prog_bus_spi_cs(0U);
        if ((sr & SPI_SR_WIP_MASK) == 0U)
        {
            return PROG_STATUS_OK;
        }
        if (prog_is_aborted())
        {
            return PROG_STATUS_ERR_ABORT;
        }
    }

    while (1)
    {
        app_led_activity();
        rt_thread_mdelay(1);
        if (prog_is_aborted())
        {
            return PROG_STATUS_ERR_ABORT;
        }
        prog_bus_spi_cs(1U);
        (void)prog_bus_spi_xfer_byte(SPI_CMD_RDSR);
        sr = prog_bus_spi_xfer_byte(0xFFU);
        prog_bus_spi_cs(0U);
        if ((sr & SPI_SR_WIP_MASK) == 0U)
        {
            return PROG_STATUS_OK;
        }
        if ((rt_tick_get() - start) >= limit)
        {
            return PROG_STATUS_ERR_TIMEOUT;
        }
    }
}

/**
 * @brief Send standard 11-byte stream completion status packet over Bulk-IN.
 *
 * @param sub_cmd    Streaming sub-command ID.
 * @param status     Final status code.
 * @param bytes_done Total bytes processed.
 * @param crc32      Final IEEE 802.3 CRC32 value.
 */
static void spi_send_stream_end(uint8_t sub_cmd,
                                uint8_t status,
                                uint32_t bytes_done,
                                uint32_t crc32)
{
    uint8_t *pkt = prog_get_buf(0U);
    static uint8_t fallback_pkt[12] __ALIGNED(4);
    uint8_t *buf = (pkt != RT_NULL) ? pkt : fallback_pkt;

    buf[0] = PROG_CMD_VENDOR_ID;
    buf[1] = sub_cmd;
    buf[2] = status;
    __UNALIGNED_UINT32_WRITE(buf + 3, bytes_done);
    __UNALIGNED_UINT32_WRITE(buf + 7, crc32);

    (void)usb_dap_stream_write(buf, 11U, 0U, 1000U);
    usb_dap_stream_finish();
}

/**
 * @brief Handle generic 512 B SPI command transfer (JEDEC ID, SFDP, RDSR/WRSR, etc.).
 */
static uint32_t spi_cmd_xfer(const uint8_t *req, uint8_t *resp, uint16_t max_resp_len)
{
    uint8_t flags = req[1];
    uint16_t tx_len = __UNALIGNED_UINT16_READ(req + 2);
    uint16_t rx_len = __UNALIGNED_UINT16_READ(req + 4);

    if ((tx_len > 496U) || (rx_len > 496U) || ((uint32_t)rx_len + 4U > max_resp_len))
    {
        resp[0] = PROG_SUB_SPI_XFER;
        resp[1] = PROG_STATUS_ERR_PARAM;
        __UNALIGNED_UINT16_WRITE(resp + 2, 0U);
        return ((uint32_t)4U << 16) | 6U;
    }

    prog_bus_spi_cs(1U);
    if (tx_len > 0U)
    {
        if (prog_bus_spi_xfer(req + 6, RT_NULL, tx_len) != 0)
        {
            prog_bus_spi_cs(0U);
            resp[0] = PROG_SUB_SPI_XFER;
            resp[1] = PROG_STATUS_ERR_TIMEOUT;
            __UNALIGNED_UINT16_WRITE(resp + 2, 0U);
            return ((uint32_t)4U << 16) | (uint32_t)(6U + tx_len);
        }
    }
    if (rx_len > 0U)
    {
        if (prog_bus_spi_xfer(RT_NULL, resp + 4, rx_len) != 0)
        {
            prog_bus_spi_cs(0U);
            resp[0] = PROG_SUB_SPI_XFER;
            resp[1] = PROG_STATUS_ERR_TIMEOUT;
            __UNALIGNED_UINT16_WRITE(resp + 2, 0U);
            return ((uint32_t)4U << 16) | (uint32_t)(6U + tx_len);
        }
    }
    if ((flags & PROG_SPI_FLAG_KEEP_CS) == 0U)
    {
        prog_bus_spi_cs(0U);
    }

    resp[0] = PROG_SUB_SPI_XFER;
    resp[1] = PROG_STATUS_OK;
    __UNALIGNED_UINT16_WRITE(resp + 2, rx_len);
    return ((uint32_t)(4U + rx_len) << 16) | (uint32_t)(6U + tx_len);
}

/**
 * @brief Handle streaming SPI read over ping-pong 2x2 KB buffers and Bulk-IN.
 */
static uint32_t spi_cmd_read_stream(const uint8_t *req)
{
    uint8_t read_op = req[1];
    uint8_t addr_bytes = req[2];
    uint8_t dummy_bytes = req[3];
    uint32_t addr = __UNALIGNED_UINT32_READ(req + 5);
    uint32_t total_len = __UNALIGNED_UINT32_READ(req + 9);
    uint8_t *buf0 = prog_get_buf(0U);
    uint8_t *buf1 = prog_get_buf(1U);
    uint32_t crc = prog_crc32_init();
    uint32_t remaining;
    uint32_t bytes_done = 0U;
    uint8_t status = PROG_STATUS_OK;
    uint8_t cur = 0U;
    uint32_t next_chunk = 0U;
    uint8_t in_flight = 0U;

    if ((buf0 == RT_NULL) || (buf1 == RT_NULL))
    {
        spi_send_stream_end(PROG_SUB_SPI_READ_STREAM, PROG_STATUS_ERR_STATE, 0U, 0U);
        return PROG_STREAM_HANDLED;
    }
    if ((total_len == 0U) || (addr_bytes > 4U) || (dummy_bytes > 8U))
    {
        spi_send_stream_end(PROG_SUB_SPI_READ_STREAM, PROG_STATUS_ERR_PARAM, 0U, 0U);
        return PROG_STREAM_HANDLED;
    }

    /* Send READY packet */
    buf0[0] = PROG_CMD_VENDOR_ID;
    buf0[1] = PROG_SUB_SPI_READ_STREAM;
    buf0[2] = PROG_STATUS_OK;
    __UNALIGNED_UINT16_WRITE(buf0 + 3, PROG_STREAM_CHUNK_SIZE);
    if (usb_dap_stream_write(buf0, 5U, 0U, SPI_USB_TIMEOUT_MS) != 0)
    {
        usb_dap_stream_finish();
        return PROG_STREAM_HANDLED;
    }

    prog_bus_spi_cs(1U);
    (void)prog_bus_spi_xfer_byte(read_op);
    if (addr_bytes > 0U)
    {
        spi_send_addr(addr, addr_bytes);
    }
    for (uint8_t i = 0U; i < dummy_bytes; i++)
    {
        (void)prog_bus_spi_xfer_byte(0xFFU);
    }

    remaining = total_len;
    while (remaining > 0U)
    {
        uint32_t chunk = (remaining > PROG_STREAM_CHUNK_SIZE) ? PROG_STREAM_CHUNK_SIZE : remaining;
        uint8_t *cur_buf = (cur == 0U) ? buf0 : buf1;
        uint8_t send_zlp;

        app_led_activity();

        if (prog_is_aborted())
        {
            status = PROG_STATUS_ERR_ABORT;
            break;
        }

        if (prog_bus_spi_xfer(RT_NULL, cur_buf, chunk) != 0)
        {
            status = PROG_STATUS_ERR_TIMEOUT;
            break;
        }
        crc = prog_crc32_update(crc, cur_buf, chunk);

        if (in_flight != 0U)
        {
            if (usb_dap_stream_write_wait(SPI_USB_TIMEOUT_MS) != 0)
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
        if (usb_dap_stream_write_wait(SPI_USB_TIMEOUT_MS) == 0)
        {
            bytes_done += next_chunk;
        }
        else if (status == PROG_STATUS_OK)
        {
            status = PROG_STATUS_ERR_USB;
        }
    }

    crc = prog_crc32_final(crc);
    spi_send_stream_end(PROG_SUB_SPI_READ_STREAM, status, bytes_done, crc);
    return PROG_STREAM_HANDLED;
}

/**
 * @brief Handle streaming SPI page programming over ping-pong 2x2 KB Bulk-OUT buffers.
 */
static uint32_t spi_cmd_write_stream(const uint8_t *req)
{
    uint8_t prog_op = req[1];
    uint8_t addr_bytes = req[2];
    uint16_t page_size = __UNALIGNED_UINT16_READ(req + 4);
    uint16_t wip_timeout_ms = __UNALIGNED_UINT16_READ(req + 6);
    uint32_t addr = __UNALIGNED_UINT32_READ(req + 8);
    uint32_t total_len = __UNALIGNED_UINT32_READ(req + 12);
    uint8_t *buf0 = prog_get_buf(0U);
    uint8_t *buf1 = prog_get_buf(1U);
    uint32_t crc = prog_crc32_init();
    uint32_t rx_rem;
    uint32_t bytes_done = 0U;
    uint8_t status = PROG_STATUS_OK;
    uint8_t cur = 0U;
    uint32_t cur_len = 0U;
    uint32_t next_expected = 0U;
    uint8_t next_armed = 0U;

    if ((buf0 == RT_NULL) || (buf1 == RT_NULL))
    {
        spi_send_stream_end(PROG_SUB_SPI_WRITE_STREAM, PROG_STATUS_ERR_STATE, 0U, 0U);
        return PROG_STREAM_HANDLED;
    }
    if ((total_len == 0U) || (addr_bytes < 2U) || (addr_bytes > 4U) || (page_size == 0U) ||
        (page_size > PROG_STREAM_CHUNK_SIZE))
    {
        spi_send_stream_end(PROG_SUB_SPI_WRITE_STREAM, PROG_STATUS_ERR_PARAM, 0U, 0U);
        return PROG_STREAM_HANDLED;
    }
    if (wip_timeout_ms == 0U)
    {
        wip_timeout_ms = 100U;
    }

    /* Pre-arm first Bulk-OUT chunk before sending READY so host cannot race ahead */
    rx_rem = total_len;
    next_expected = (rx_rem > PROG_STREAM_CHUNK_SIZE) ? PROG_STREAM_CHUNK_SIZE : rx_rem;
    if (usb_dap_stream_read_start(buf0, next_expected) != 0)
    {
        spi_send_stream_end(PROG_SUB_SPI_WRITE_STREAM, PROG_STATUS_ERR_USB, 0U, 0U);
        return PROG_STREAM_HANDLED;
    }

    /* Send READY packet */
    buf1[0] = PROG_CMD_VENDOR_ID;
    buf1[1] = PROG_SUB_SPI_WRITE_STREAM;
    buf1[2] = PROG_STATUS_OK;
    __UNALIGNED_UINT16_WRITE(buf1 + 3, PROG_STREAM_CHUNK_SIZE);
    if (usb_dap_stream_write(buf1, 5U, 0U, SPI_USB_TIMEOUT_MS) != 0)
    {
        usb_dap_stream_finish();
        return PROG_STREAM_HANDLED;
    }

    if ((usb_dap_stream_read_wait(&cur_len, SPI_USB_TIMEOUT_MS) != 0) ||
        (cur_len != next_expected))
    {
        status = prog_is_aborted() ? PROG_STATUS_ERR_ABORT : PROG_STATUS_ERR_USB;
        crc = prog_crc32_final(crc);
        spi_send_stream_end(PROG_SUB_SPI_WRITE_STREAM, status, 0U, crc);
        return PROG_STREAM_HANDLED;
    }
    rx_rem -= cur_len;

    while (cur_len > 0U)
    {
        uint8_t *cur_buf = (cur == 0U) ? buf0 : buf1;
        uint32_t offset = 0U;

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

        crc = prog_crc32_update(crc, cur_buf, cur_len);

        while (offset < cur_len)
        {
            uint32_t page_off = addr % page_size;
            uint32_t prog_len = page_size - page_off;

            if (prog_len > (cur_len - offset))
            {
                prog_len = cur_len - offset;
            }
            if (prog_is_aborted())
            {
                status = PROG_STATUS_ERR_ABORT;
                break;
            }

            spi_write_enable();
            prog_bus_spi_cs(1U);
            (void)prog_bus_spi_xfer_byte(prog_op);
            spi_send_addr(addr, addr_bytes);
            if (prog_bus_spi_xfer(cur_buf + offset, RT_NULL, prog_len) != 0)
            {
                prog_bus_spi_cs(0U);
                status = PROG_STATUS_ERR_TIMEOUT;
                break;
            }
            prog_bus_spi_cs(0U);

            status = spi_wait_wip(wip_timeout_ms);
            if (status != PROG_STATUS_OK)
            {
                break;
            }

            addr += prog_len;
            offset += prog_len;
            bytes_done += prog_len;
        }

        if (status != PROG_STATUS_OK)
        {
            break;
        }

        if (next_armed == 0U)
        {
            break;
        }

        if ((usb_dap_stream_read_wait(&cur_len, SPI_USB_TIMEOUT_MS) != 0) ||
            (cur_len != next_expected))
        {
            status = prog_is_aborted() ? PROG_STATUS_ERR_ABORT : PROG_STATUS_ERR_USB;
            break;
        }
        rx_rem -= cur_len;
        cur ^= 1U;
    }

    crc = prog_crc32_final(crc);
    spi_send_stream_end(PROG_SUB_SPI_WRITE_STREAM, status, bytes_done, crc);
    return PROG_STREAM_HANDLED;
}

/**
 * @brief Handle parameterized SPI sector/block/chip erase with WIP polling.
 */
static uint32_t spi_cmd_erase(const uint8_t *req, uint8_t *resp)
{
    uint8_t erase_op = req[1];
    uint8_t addr_bytes = req[2];
    uint32_t addr = __UNALIGNED_UINT32_READ(req + 3);
    uint32_t timeout_ms = __UNALIGNED_UINT32_READ(req + 7);
    uint8_t status;

    if (addr_bytes > 4U)
    {
        resp[0] = PROG_SUB_SPI_ERASE;
        resp[1] = PROG_STATUS_ERR_PARAM;
        return ((uint32_t)2U << 16) | 11U;
    }
    if (timeout_ms == 0U)
    {
        timeout_ms = 5000U;
    }

    spi_write_enable();
    prog_bus_spi_cs(1U);
    (void)prog_bus_spi_xfer_byte(erase_op);
    if (addr_bytes > 0U)
    {
        spi_send_addr(addr, addr_bytes);
    }
    prog_bus_spi_cs(0U);

    status = spi_wait_wip(timeout_ms);
    resp[0] = PROG_SUB_SPI_ERASE;
    resp[1] = status;
    return ((uint32_t)2U << 16) | 11U;
}

/**
 * @brief Compute IEEE 802.3 CRC32 directly on-chip over SPI2 DMA without USB payload traffic.
 */
static uint32_t spi_cmd_crc32(const uint8_t *req, uint8_t *resp)
{
    uint8_t read_op = req[1];
    uint8_t addr_bytes = req[2];
    uint8_t dummy_bytes = req[3];
    uint32_t addr = __UNALIGNED_UINT32_READ(req + 5);
    uint32_t total_len = __UNALIGNED_UINT32_READ(req + 9);
    uint8_t *buf = prog_get_buf(0U);
    uint32_t crc = prog_crc32_init();
    uint32_t remaining = total_len;
    uint32_t iter = 0U;
    uint8_t status = PROG_STATUS_OK;

    if (buf == RT_NULL)
    {
        resp[0] = PROG_SUB_SPI_CRC32;
        resp[1] = PROG_STATUS_ERR_STATE;
        __UNALIGNED_UINT32_WRITE(resp + 2, 0U);
        return ((uint32_t)6U << 16) | 13U;
    }
    if ((total_len == 0U) || (addr_bytes > 4U) || (dummy_bytes > 8U))
    {
        resp[0] = PROG_SUB_SPI_CRC32;
        resp[1] = PROG_STATUS_ERR_PARAM;
        __UNALIGNED_UINT32_WRITE(resp + 2, 0U);
        return ((uint32_t)6U << 16) | 13U;
    }

    prog_bus_spi_cs(1U);
    (void)prog_bus_spi_xfer_byte(read_op);
    if (addr_bytes > 0U)
    {
        spi_send_addr(addr, addr_bytes);
    }
    for (uint8_t i = 0U; i < dummy_bytes; i++)
    {
        (void)prog_bus_spi_xfer_byte(0xFFU);
    }

    while (remaining > 0U)
    {
        uint32_t chunk = (remaining > PROG_STREAM_CHUNK_SIZE) ? PROG_STREAM_CHUNK_SIZE : remaining;

        app_led_activity();

        if (prog_is_aborted())
        {
            status = PROG_STATUS_ERR_ABORT;
            break;
        }
        if (prog_bus_spi_xfer(RT_NULL, buf, chunk) != 0)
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

    resp[0] = PROG_SUB_SPI_CRC32;
    resp[1] = status;
    __UNALIGNED_UINT32_WRITE(resp + 2, crc);
    return ((uint32_t)6U << 16) | 13U;
}

/**
 * @brief Dispatch 25/95 SPI programmer sub-commands.
 *
 * @param sub_cmd      SPI sub-command ID.
 * @param req          Pointer to Vendor2 request payload starting at sub_cmd.
 * @param resp         Pointer to Vendor2 response buffer starting at sub_cmd.
 * @param max_resp_len Maximum writable bytes in resp.
 *
 * @return Packed ((resp_len << 16) | req_len) or PROG_STREAM_HANDLED.
 */
uint32_t prog_spi_handle(uint8_t sub_cmd,
                         const uint8_t *req,
                         uint8_t *resp,
                         uint16_t max_resp_len)
{
    switch (sub_cmd)
    {
        case PROG_SUB_SPI_XFER:
            return spi_cmd_xfer(req, resp, max_resp_len);
        case PROG_SUB_SPI_READ_STREAM:
            return spi_cmd_read_stream(req);
        case PROG_SUB_SPI_WRITE_STREAM:
            return spi_cmd_write_stream(req);
        case PROG_SUB_SPI_ERASE:
            return spi_cmd_erase(req, resp);
        case PROG_SUB_SPI_CRC32:
            return spi_cmd_crc32(req, resp);
        default:
            resp[0] = sub_cmd;
            resp[1] = PROG_STATUS_ERR_UNSUP;
            return ((uint32_t)2U << 16) | 1U;
    }
}

#endif /* DAP_PROG != 0 */
