/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-11-29     SecondHandCoder       first version.
 */

#include "prog_i2c.h"

#if (DAP_PROG != 0)

#include <rtthread.h>
#include "app_led.h"
#include "ch32f205_prog_bus.h"
#include "ch32f20x.h"
#include "prog_main.h"

/**
 * @brief Compute 7-bit I2C device address including block-select bits from mem_addr.
 */
static uint8_t i2c_make_dev_addr(uint8_t base_dev_7b,
                                 uint8_t addr_bytes,
                                 uint8_t blk_bits,
                                 uint32_t mem_addr)
{
    uint8_t mask;
    uint8_t blk_val;

    if (blk_bits == 0U)
    {
        return base_dev_7b;
    }
    mask = (uint8_t)((1U << blk_bits) - 1U);
    blk_val = (uint8_t)((mem_addr >> ((uint32_t)addr_bytes * 8U)) & mask);
    return (uint8_t)((base_dev_7b & ~mask) | blk_val);
}

/**
 * @brief Send internal memory address bytes (1 or 2 bytes, MSB first) and check ACK.
 */
static uint8_t i2c_send_mem_addr(uint8_t addr_bytes, uint32_t mem_addr)
{
    uint8_t ack = 0U;

    if (addr_bytes == 2U)
    {
        (void)prog_bus_i2c_write_byte((uint8_t)((mem_addr >> 8U) & 0xFFU), &ack);
        if (ack == 0U)
        {
            return 0U;
        }
    }
    (void)prog_bus_i2c_write_byte((uint8_t)(mem_addr & 0xFFU), &ack);
    return ack;
}

/**
 * @brief Poll 24xx EEPROM until internal write cycle completes (device ACKs) or timeout.
 */
static uint8_t i2c_poll_ack(uint8_t dev_7b, uint16_t timeout_ms)
{
    rt_tick_t start = rt_tick_get();
    rt_tick_t limit = rt_tick_from_millisecond(timeout_ms);
    uint8_t ack = 0U;

    while (1)
    {
        if (prog_is_aborted())
        {
            return PROG_STATUS_ERR_ABORT;
        }

        prog_bus_i2c_start();
        (void)prog_bus_i2c_write_byte((uint8_t)(dev_7b << 1U), &ack);
        prog_bus_i2c_stop();

        if (ack != 0U)
        {
            return PROG_STATUS_OK;
        }
        if ((rt_tick_get() - start) >= limit)
        {
            return PROG_STATUS_ERR_TIMEOUT;
        }
        rt_thread_mdelay(1);
    }
}

/**
 * @brief Read len bytes sequentially from 24xx EEPROM starting at mem_addr.
 */
static uint8_t i2c_read_seq(uint8_t base_dev_7b,
                            uint8_t addr_bytes,
                            uint8_t blk_bits,
                            uint32_t mem_addr,
                            uint8_t *out,
                            uint32_t len,
                            uint32_t *crc_io)
{
    uint8_t dev = i2c_make_dev_addr(base_dev_7b, addr_bytes, blk_bits, mem_addr);
    uint8_t ack = 0U;

    prog_bus_i2c_start();
    (void)prog_bus_i2c_write_byte((uint8_t)(dev << 1U), &ack);
    if ((ack == 0U) || (i2c_send_mem_addr(addr_bytes, mem_addr) == 0U))
    {
        prog_bus_i2c_stop();
        return PROG_STATUS_ERR_NACK;
    }

    prog_bus_i2c_start();
    (void)prog_bus_i2c_write_byte((uint8_t)((dev << 1U) | 1U), &ack);
    if (ack == 0U)
    {
        prog_bus_i2c_stop();
        return PROG_STATUS_ERR_NACK;
    }

    for (uint32_t i = 0U; i < len; i++)
    {
        uint8_t send_ack = ((i + 1U) < len) ? 1U : 0U;
        uint8_t b = prog_bus_i2c_read_byte(send_ack);

        if ((i & 0x1FU) == 0U)
        {
            app_led_activity();
        }
        if (out != RT_NULL)
        {
            out[i] = b;
        }
        if (crc_io != RT_NULL)
        {
            *crc_io = prog_crc32_update(*crc_io, &b, 1U);
        }
    }
    prog_bus_i2c_stop();
    return PROG_STATUS_OK;
}

/**
 * @brief Generic I2C write-then-repeated-start-read command.
 */
static uint32_t i2c_cmd_xfer(const uint8_t *req, uint8_t *resp, uint16_t max_resp_len)
{
    uint8_t dev = req[1] & 0x7FU;
    uint16_t tx_len = __UNALIGNED_UINT16_READ(req + 2);
    uint16_t rx_len = __UNALIGNED_UINT16_READ(req + 4);
    uint8_t ack = 0U;
    uint8_t status = PROG_STATUS_OK;

    if ((tx_len > PROG_MAX_I2C_PAYLOAD) || (rx_len > PROG_MAX_I2C_PAYLOAD) ||
        ((uint32_t)rx_len + 4U > max_resp_len))
    {
        resp[0] = PROG_SUB_I2C_XFER;
        resp[1] = PROG_STATUS_ERR_PARAM;
        __UNALIGNED_UINT16_WRITE(resp + 2, 0U);
        return ((uint32_t)4U << 16) | 6U;
    }

    if (tx_len > 0U)
    {
        prog_bus_i2c_start();
        (void)prog_bus_i2c_write_byte((uint8_t)(dev << 1U), &ack);
        if (ack == 0U)
        {
            status = PROG_STATUS_ERR_NACK;
        }
        else
        {
            for (uint16_t i = 0U; i < tx_len; i++)
            {
                (void)prog_bus_i2c_write_byte(req[6U + i], &ack);
                if (ack == 0U)
                {
                    status = PROG_STATUS_ERR_NACK;
                    break;
                }
            }
        }
    }

    if ((status == PROG_STATUS_OK) && ((rx_len > 0U) || (tx_len == 0U)))
    {
        prog_bus_i2c_start();
        (void)prog_bus_i2c_write_byte((uint8_t)((dev << 1U) | ((rx_len > 0U) ? 1U : 0U)), &ack);
        if (ack == 0U)
        {
            status = PROG_STATUS_ERR_NACK;
        }
        else
        {
            for (uint16_t i = 0U; i < rx_len; i++)
            {
                uint8_t send_ack = ((uint16_t)(i + 1U) < rx_len) ? 1U : 0U;

                resp[4U + i] = prog_bus_i2c_read_byte(send_ack);
            }
        }
    }

    prog_bus_i2c_stop();

    resp[0] = PROG_SUB_I2C_XFER;
    resp[1] = status;
    if (status != PROG_STATUS_OK)
    {
        rx_len = 0U;
    }
    __UNALIGNED_UINT16_WRITE(resp + 2, rx_len);
    return ((uint32_t)(4U + rx_len) << 16) | (uint32_t)(6U + tx_len);
}

/**
 * @brief Parameterized 24xx I2C EEPROM read.
 */
static uint32_t i2c_cmd_read(const uint8_t *req, uint8_t *resp, uint16_t max_resp_len)
{
    uint8_t dev_7b = req[1] & 0x7FU;
    uint8_t addr_bytes = req[2];
    uint8_t blk_bits = req[3];
    uint32_t mem_addr = __UNALIGNED_UINT32_READ(req + 5);
    uint16_t len = __UNALIGNED_UINT16_READ(req + 9);
    uint8_t status;

    if ((len == 0U) || (len > PROG_MAX_I2C_PAYLOAD) || ((addr_bytes != 1U) && (addr_bytes != 2U)) ||
        (blk_bits > 4U) || ((uint32_t)len + 4U > max_resp_len))
    {
        resp[0] = PROG_SUB_I2C_READ;
        resp[1] = PROG_STATUS_ERR_PARAM;
        __UNALIGNED_UINT16_WRITE(resp + 2, 0U);
        return ((uint32_t)4U << 16) | 11U;
    }

    status = i2c_read_seq(dev_7b, addr_bytes, blk_bits, mem_addr, resp + 4, len, RT_NULL);
    resp[0] = PROG_SUB_I2C_READ;
    resp[1] = status;
    if (status != PROG_STATUS_OK)
    {
        len = 0U;
    }
    __UNALIGNED_UINT16_WRITE(resp + 2, len);
    return ((uint32_t)(4U + len) << 16) | 11U;
}

/**
 * @brief Parameterized 24xx I2C EEPROM page-split write with ACK polling.
 */
static uint32_t i2c_cmd_write(const uint8_t *req, uint8_t *resp)
{
    uint8_t dev_7b = req[1] & 0x7FU;
    uint8_t addr_bytes = req[2];
    uint8_t blk_bits = req[3];
    uint16_t page_size = __UNALIGNED_UINT16_READ(req + 5);
    uint16_t ack_timeout_ms = __UNALIGNED_UINT16_READ(req + 7);
    uint32_t mem_addr = __UNALIGNED_UINT32_READ(req + 9);
    uint16_t len = __UNALIGNED_UINT16_READ(req + 13);
    const uint8_t *data = req + 15;
    uint16_t offset = 0U;
    uint8_t status = PROG_STATUS_OK;

    if ((len == 0U) || (len > 480U) || ((addr_bytes != 1U) && (addr_bytes != 2U)) ||
        (blk_bits > 4U) || (page_size == 0U))
    {
        resp[0] = PROG_SUB_I2C_WRITE;
        resp[1] = PROG_STATUS_ERR_PARAM;
        __UNALIGNED_UINT16_WRITE(resp + 2, 0U);
        return ((uint32_t)4U << 16) | 15U;
    }
    if (ack_timeout_ms == 0U)
    {
        ack_timeout_ms = 50U;
    }

    while (offset < len)
    {
        uint32_t page_off = mem_addr % page_size;
        uint32_t chunk = page_size - page_off;
        uint8_t dev = i2c_make_dev_addr(dev_7b, addr_bytes, blk_bits, mem_addr);
        uint8_t ack = 0U;

        app_led_activity();

        if (chunk > (uint32_t)(len - offset))
        {
            chunk = (uint32_t)(len - offset);
        }
        if (prog_is_aborted())
        {
            status = PROG_STATUS_ERR_ABORT;
            break;
        }

        prog_bus_i2c_start();
        (void)prog_bus_i2c_write_byte((uint8_t)(dev << 1U), &ack);
        if ((ack == 0U) || (i2c_send_mem_addr(addr_bytes, mem_addr) == 0U))
        {
            prog_bus_i2c_stop();
            status = PROG_STATUS_ERR_NACK;
            break;
        }

        for (uint32_t i = 0U; i < chunk; i++)
        {
            (void)prog_bus_i2c_write_byte(data[offset + i], &ack);
            if (ack == 0U)
            {
                status = PROG_STATUS_ERR_NACK;
                break;
            }
        }
        prog_bus_i2c_stop();

        if (status != PROG_STATUS_OK)
        {
            break;
        }

        status = i2c_poll_ack(dev, ack_timeout_ms);
        if (status != PROG_STATUS_OK)
        {
            break;
        }

        mem_addr += chunk;
        offset += (uint16_t)chunk;
    }

    resp[0] = PROG_SUB_I2C_WRITE;
    resp[1] = status;
    __UNALIGNED_UINT16_WRITE(resp + 2, offset);
    return ((uint32_t)4U << 16) | (uint32_t)(15U + len);
}

/**
 * @brief Compute on-chip IEEE 802.3 CRC32 across a 24xx I2C EEPROM range.
 */
static uint32_t i2c_cmd_crc32(const uint8_t *req, uint8_t *resp)
{
    uint8_t dev_7b = req[1] & 0x7FU;
    uint8_t addr_bytes = req[2];
    uint8_t blk_bits = req[3];
    uint32_t mem_addr = __UNALIGNED_UINT32_READ(req + 5);
    uint32_t total_len = __UNALIGNED_UINT32_READ(req + 9);
    uint32_t crc = prog_crc32_init();
    uint32_t remaining = total_len;
    uint8_t status = PROG_STATUS_OK;

    if ((total_len == 0U) || ((addr_bytes != 1U) && (addr_bytes != 2U)) || (blk_bits > 4U))
    {
        resp[0] = PROG_SUB_I2C_CRC32;
        resp[1] = PROG_STATUS_ERR_PARAM;
        __UNALIGNED_UINT32_WRITE(resp + 2, 0U);
        return ((uint32_t)6U << 16) | 13U;
    }

    while (remaining > 0U)
    {
        uint32_t chunk = (remaining > 256U) ? 256U : remaining;

        app_led_activity();

        if (prog_is_aborted())
        {
            status = PROG_STATUS_ERR_ABORT;
            break;
        }
        status = i2c_read_seq(dev_7b, addr_bytes, blk_bits, mem_addr, RT_NULL, chunk, &crc);
        if (status != PROG_STATUS_OK)
        {
            break;
        }
        mem_addr += chunk;
        remaining -= chunk;
        rt_thread_yield();
    }

    crc = prog_crc32_final(crc);
    resp[0] = PROG_SUB_I2C_CRC32;
    resp[1] = status;
    __UNALIGNED_UINT32_WRITE(resp + 2, crc);
    return ((uint32_t)6U << 16) | 13U;
}

/**
 * @brief Dispatch 24xx I2C EEPROM programmer sub-commands.
 *
 * @param sub_cmd      I2C sub-command ID.
 * @param req          Pointer to Vendor2 request payload starting at sub_cmd.
 * @param resp         Pointer to Vendor2 response buffer starting at sub_cmd.
 * @param max_resp_len Maximum writable bytes in resp.
 *
 * @return Packed ((resp_len << 16) | req_len).
 */
uint32_t prog_i2c_handle(uint8_t sub_cmd,
                         const uint8_t *req,
                         uint8_t *resp,
                         uint16_t max_resp_len)
{
    switch (sub_cmd)
    {
        case PROG_SUB_I2C_XFER:
            return i2c_cmd_xfer(req, resp, max_resp_len);
        case PROG_SUB_I2C_READ:
            return i2c_cmd_read(req, resp, max_resp_len);
        case PROG_SUB_I2C_WRITE:
            return i2c_cmd_write(req, resp);
        case PROG_SUB_I2C_CRC32:
            return i2c_cmd_crc32(req, resp);
        default:
            resp[0] = sub_cmd;
            resp[1] = PROG_STATUS_ERR_UNSUP;
            return ((uint32_t)2U << 16) | 1U;
    }
}

#endif /* DAP_PROG != 0 */
