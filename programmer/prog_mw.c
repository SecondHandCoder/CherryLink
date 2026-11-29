/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-11-29     SecondHandCoder       first version.
 */

#include "prog_mw.h"

#if (DAP_PROG != 0)

#include <rtthread.h>
#include "ch32f205_prog_bus.h"
#include "ch32f20x.h"
#include "prog_main.h"

/**
 * @brief Toggle Microwire CS low then high and poll DO=1 for Ready/Busy completion.
 */
static uint8_t mw_wait_ready(uint16_t timeout_ms)
{
    rt_tick_t start = rt_tick_get();
    rt_tick_t limit = rt_tick_from_millisecond(timeout_ms);

    prog_bus_mw_cs(0U);
    prog_bus_mw_cs(1U);

    for (uint32_t i = 0U; i < 16U; i++)
    {
        if (prog_bus_mw_read_do() != 0U)
        {
            prog_bus_mw_cs(0U);
            return PROG_STATUS_OK;
        }
        if (prog_is_aborted())
        {
            prog_bus_mw_cs(0U);
            return PROG_STATUS_ERR_ABORT;
        }
    }

    while (1)
    {
        rt_thread_mdelay(1);
        if (prog_is_aborted())
        {
            prog_bus_mw_cs(0U);
            return PROG_STATUS_ERR_ABORT;
        }
        if (prog_bus_mw_read_do() != 0U)
        {
            prog_bus_mw_cs(0U);
            return PROG_STATUS_OK;
        }
        if ((rt_tick_get() - start) >= limit)
        {
            prog_bus_mw_cs(0U);
            return PROG_STATUS_ERR_TIMEOUT;
        }
    }
}

/**
 * @brief Handle Microwire control commands: EWEN, EWDS, ERAL, WRAL.
 */
static uint32_t mw_cmd_op(const uint8_t *req, uint8_t *resp)
{
    uint8_t addr_bits = req[1];
    uint8_t org_16bit = req[2];
    uint8_t op = req[3];
    uint16_t data = __UNALIGNED_UINT16_READ(req + 5);
    uint16_t timeout_ms = __UNALIGNED_UINT16_READ(req + 7);
    uint32_t top2;
    uint8_t need_wait = 0U;
    uint8_t status = PROG_STATUS_OK;

    if ((addr_bits < 6U) || (addr_bits > 11U))
    {
        resp[0] = PROG_SUB_MW_CMD;
        resp[1] = PROG_STATUS_ERR_PARAM;
        return ((uint32_t)2U << 16) | 9U;
    }
    if (timeout_ms == 0U)
    {
        timeout_ms = 50U;
    }

    switch (op)
    {
        case PROG_MW_OP_EWEN:
            top2 = 0x3U;
            break;
        case PROG_MW_OP_EWDS:
            top2 = 0x0U;
            break;
        case PROG_MW_OP_ERAL:
            top2 = 0x2U;
            need_wait = 1U;
            break;
        case PROG_MW_OP_WRAL:
            top2 = 0x1U;
            need_wait = 1U;
            break;
        default:
            resp[0] = PROG_SUB_MW_CMD;
            resp[1] = PROG_STATUS_ERR_PARAM;
            return ((uint32_t)2U << 16) | 9U;
    }

    prog_bus_mw_cs(1U);
    prog_bus_mw_write_bits(0x4U, 3U); /* Start=1, Opcode=00 */
    prog_bus_mw_write_bits(top2 << (addr_bits - 2U), addr_bits);
    if (op == PROG_MW_OP_WRAL)
    {
        prog_bus_mw_write_bits(org_16bit ? data : (data & 0xFFU), org_16bit ? 16U : 8U);
    }

    if (need_wait != 0U)
    {
        status = mw_wait_ready(timeout_ms);
    }
    else
    {
        prog_bus_mw_cs(0U);
    }

    resp[0] = PROG_SUB_MW_CMD;
    resp[1] = status;
    return ((uint32_t)2U << 16) | 9U;
}

/**
 * @brief Sequential read from 93xx Microwire EEPROM.
 */
static uint32_t mw_cmd_read(const uint8_t *req, uint8_t *resp, uint16_t max_resp_len)
{
    uint8_t addr_bits = req[1];
    uint8_t org_16bit = req[2];
    uint16_t start_addr = __UNALIGNED_UINT16_READ(req + 3);
    uint16_t count = __UNALIGNED_UINT16_READ(req + 5);
    uint32_t unit_bytes = org_16bit ? 2U : 1U;
    uint32_t byte_len = (uint32_t)count * unit_bytes;
    uint32_t addr_mask;

    if ((addr_bits < 6U) || (addr_bits > 11U) || (count == 0U) ||
        (byte_len > PROG_MAX_MW_PAYLOAD) || ((byte_len + 4U) > max_resp_len))
    {
        resp[0] = PROG_SUB_MW_READ;
        resp[1] = PROG_STATUS_ERR_PARAM;
        __UNALIGNED_UINT16_WRITE(resp + 2, 0U);
        return ((uint32_t)4U << 16) | 7U;
    }

    addr_mask = (1UL << addr_bits) - 1UL;
    prog_bus_mw_cs(1U);
    prog_bus_mw_write_bits(0x6U, 3U); /* Start=1, Opcode=10 (READ) */
    prog_bus_mw_write_bits(start_addr & addr_mask, addr_bits);

    for (uint16_t i = 0U; i < count; i++)
    {
        if (org_16bit != 0U)
        {
            uint16_t w = (uint16_t)prog_bus_mw_read_bits(16U);

            __UNALIGNED_UINT16_WRITE(resp + 4U + ((uint32_t)i * 2U), w);
        }
        else
        {
            resp[4U + i] = (uint8_t)prog_bus_mw_read_bits(8U);
        }
    }
    prog_bus_mw_cs(0U);

    resp[0] = PROG_SUB_MW_READ;
    resp[1] = PROG_STATUS_OK;
    __UNALIGNED_UINT16_WRITE(resp + 2, (uint16_t)byte_len);
    return ((uint32_t)(4U + byte_len) << 16) | 7U;
}

/**
 * @brief Write words or bytes into 93xx Microwire EEPROM with Ready/Busy polling.
 */
static uint32_t mw_cmd_write(const uint8_t *req, uint8_t *resp)
{
    uint8_t addr_bits = req[1];
    uint8_t org_16bit = req[2];
    uint16_t start_addr = __UNALIGNED_UINT16_READ(req + 3);
    uint16_t count = __UNALIGNED_UINT16_READ(req + 5);
    uint16_t timeout_ms = __UNALIGNED_UINT16_READ(req + 7);
    uint32_t unit_bytes = org_16bit ? 2U : 1U;
    uint32_t byte_len = (uint32_t)count * unit_bytes;
    uint32_t addr_mask;
    uint16_t done = 0U;
    uint8_t status = PROG_STATUS_OK;

    if ((addr_bits < 6U) || (addr_bits > 11U) || (count == 0U) || (byte_len > 480U))
    {
        resp[0] = PROG_SUB_MW_WRITE;
        resp[1] = PROG_STATUS_ERR_PARAM;
        __UNALIGNED_UINT16_WRITE(resp + 2, 0U);
        return ((uint32_t)4U << 16) | 9U;
    }
    if (timeout_ms == 0U)
    {
        timeout_ms = 30U;
    }

    addr_mask = (1UL << addr_bits) - 1UL;
    for (uint16_t i = 0U; i < count; i++)
    {
        uint16_t unit_val;

        if (prog_is_aborted())
        {
            status = PROG_STATUS_ERR_ABORT;
            break;
        }
        if (org_16bit != 0U)
        {
            unit_val = __UNALIGNED_UINT16_READ(req + 9U + ((uint32_t)i * 2U));
        }
        else
        {
            unit_val = req[9U + i];
        }

        prog_bus_mw_cs(1U);
        prog_bus_mw_write_bits(0x5U, 3U); /* Start=1, Opcode=01 (WRITE) */
        prog_bus_mw_write_bits((start_addr + i) & addr_mask, addr_bits);
        prog_bus_mw_write_bits(unit_val, org_16bit ? 16U : 8U);

        status = mw_wait_ready(timeout_ms);
        if (status != PROG_STATUS_OK)
        {
            break;
        }
        done++;
    }

    resp[0] = PROG_SUB_MW_WRITE;
    resp[1] = status;
    __UNALIGNED_UINT16_WRITE(resp + 2, done);
    return ((uint32_t)4U << 16) | (uint32_t)(9U + byte_len);
}

/**
 * @brief Erase one address location in 93xx Microwire EEPROM.
 */
static uint32_t mw_cmd_erase(const uint8_t *req, uint8_t *resp)
{
    uint8_t addr_bits = req[1];
    uint16_t addr = __UNALIGNED_UINT16_READ(req + 3);
    uint16_t timeout_ms = __UNALIGNED_UINT16_READ(req + 5);
    uint32_t addr_mask;
    uint8_t status;

    if ((addr_bits < 6U) || (addr_bits > 11U))
    {
        resp[0] = PROG_SUB_MW_ERASE;
        resp[1] = PROG_STATUS_ERR_PARAM;
        return ((uint32_t)2U << 16) | 7U;
    }
    if (timeout_ms == 0U)
    {
        timeout_ms = 30U;
    }

    addr_mask = (1UL << addr_bits) - 1UL;
    prog_bus_mw_cs(1U);
    prog_bus_mw_write_bits(0x7U, 3U); /* Start=1, Opcode=11 (ERASE) */
    prog_bus_mw_write_bits(addr & addr_mask, addr_bits);
    status = mw_wait_ready(timeout_ms);

    resp[0] = PROG_SUB_MW_ERASE;
    resp[1] = status;
    return ((uint32_t)2U << 16) | 7U;
}

/**
 * @brief Compute on-chip IEEE 802.3 CRC32 over 93xx Microwire EEPROM range (little-endian bytes).
 */
static uint32_t mw_cmd_crc32(const uint8_t *req, uint8_t *resp)
{
    uint8_t addr_bits = req[1];
    uint8_t org_16bit = req[2];
    uint16_t start_addr = __UNALIGNED_UINT16_READ(req + 3);
    uint16_t count = __UNALIGNED_UINT16_READ(req + 5);
    uint32_t addr_mask;
    uint32_t crc = prog_crc32_init();

    if ((addr_bits < 6U) || (addr_bits > 11U) || (count == 0U))
    {
        resp[0] = PROG_SUB_MW_CRC32;
        resp[1] = PROG_STATUS_ERR_PARAM;
        __UNALIGNED_UINT32_WRITE(resp + 2, 0U);
        return ((uint32_t)6U << 16) | 7U;
    }

    addr_mask = (1UL << addr_bits) - 1UL;
    prog_bus_mw_cs(1U);
    prog_bus_mw_write_bits(0x6U, 3U);
    prog_bus_mw_write_bits(start_addr & addr_mask, addr_bits);

    for (uint16_t i = 0U; i < count; i++)
    {
        if (org_16bit != 0U)
        {
            uint16_t w = (uint16_t)prog_bus_mw_read_bits(16U);
            uint8_t raw[2];

            raw[0] = (uint8_t)(w & 0xFFU);
            raw[1] = (uint8_t)((w >> 8U) & 0xFFU);
            crc = prog_crc32_update(crc, raw, 2U);
        }
        else
        {
            uint8_t b = (uint8_t)prog_bus_mw_read_bits(8U);

            crc = prog_crc32_update(crc, &b, 1U);
        }
    }
    prog_bus_mw_cs(0U);

    crc = prog_crc32_final(crc);
    resp[0] = PROG_SUB_MW_CRC32;
    resp[1] = PROG_STATUS_OK;
    __UNALIGNED_UINT32_WRITE(resp + 2, crc);
    return ((uint32_t)6U << 16) | 7U;
}

/**
 * @brief Dispatch 93xx Microwire EEPROM programmer sub-commands.
 *
 * @param sub_cmd      Microwire sub-command ID.
 * @param req          Pointer to Vendor2 request payload starting at sub_cmd.
 * @param resp         Pointer to Vendor2 response buffer starting at sub_cmd.
 * @param max_resp_len Maximum writable bytes in resp.
 *
 * @return Packed ((resp_len << 16) | req_len).
 */
uint32_t prog_mw_handle(uint8_t sub_cmd,
                        const uint8_t *req,
                        uint8_t *resp,
                        uint16_t max_resp_len)
{
    switch (sub_cmd)
    {
        case PROG_SUB_MW_CMD:
            return mw_cmd_op(req, resp);
        case PROG_SUB_MW_READ:
            return mw_cmd_read(req, resp, max_resp_len);
        case PROG_SUB_MW_WRITE:
            return mw_cmd_write(req, resp);
        case PROG_SUB_MW_ERASE:
            return mw_cmd_erase(req, resp);
        case PROG_SUB_MW_CRC32:
            return mw_cmd_crc32(req, resp);
        default:
            resp[0] = sub_cmd;
            resp[1] = PROG_STATUS_ERR_UNSUP;
            return ((uint32_t)2U << 16) | 1U;
    }
}

#endif /* DAP_PROG != 0 */
