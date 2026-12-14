/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-11-29     SecondHandCoder       first version.
 */

#include "prog_main.h"

#if (DAP_PROG != 0)

#include <rtthread.h>
#include "app_led.h"
#include "ch32f205_prog_bus.h"
#include "ch32f20x.h"
#include "dap_main.h"
#include "prog_i2c.h"
#include "prog_isd.h"
#include "prog_spi.h"
#include "usb_cdc.h"
#include "usb_dap.h"

typedef struct
{
    uint8_t active;
    uint8_t bus_mode;
    volatile uint8_t abort_flag;
    uint32_t actual_clk_hz;
    uint8_t *buf_base;
} prog_ctx_t;

static prog_ctx_t s_prog_ctx;

/* Reflected IEEE 802.3 CRC32 (poly 0xEDB88320) 4-bit nibble lookup table (64 bytes RO-data) */
static const uint32_t s_crc32_nibble[16] = {
    0x00000000UL, 0x1DB71064UL, 0x3B6E20C8UL, 0x26D930ACUL, 0x76DC4190UL, 0x6B6B51F4UL,
    0x4DB26158UL, 0x5005713CUL, 0xEDB88320UL, 0xF00F9344UL, 0xD6D6A3E8UL, 0xCB61B38CUL,
    0x9B64C2B0UL, 0x86D3D2D4UL, 0xA00AE278UL, 0xBDBDF21CUL,
};

/**
 * @brief Initialize IEEE 802.3 CRC32 running accumulator.
 *
 * @return Initial CRC state.
 */
uint32_t prog_crc32_init(void)
{
    return 0xFFFFFFFFUL;
}

/**
 * @brief Feed bytes into IEEE 802.3 CRC32 running accumulator.
 *
 * @param crc  Current CRC state.
 * @param data Input byte buffer.
 * @param len  Byte count.
 *
 * @return Updated CRC state.
 */
uint32_t prog_crc32_update(uint32_t crc, const uint8_t *data, uint32_t len)
{
    for (uint32_t i = 0U; i < len; i++)
    {
        crc ^= (uint32_t)data[i];
        crc = (crc >> 4U) ^ s_crc32_nibble[crc & 0x0FUL];
        crc = (crc >> 4U) ^ s_crc32_nibble[crc & 0x0FUL];
    }
    return crc;
}

/**
 * @brief Finalize IEEE 802.3 CRC32 (matches Python zlib.crc32).
 *
 * @param crc Current CRC state.
 *
 * @return Final 32-bit CRC.
 */
uint32_t prog_crc32_final(uint32_t crc)
{
    return crc ^ 0xFFFFFFFFUL;
}

/**
 * @brief Return pointer to dynamic 2 KB ping-pong buffer slot (0 or 1).
 *
 * @param idx Buffer slot index (0 or 1).
 *
 * @return Pointer to 2 KB aligned buffer, or RT_NULL if programmer is inactive.
 */
uint8_t *prog_get_buf(uint8_t idx)
{
    if ((s_prog_ctx.buf_base == RT_NULL) || (idx > 1U))
    {
        return RT_NULL;
    }
    return s_prog_ctx.buf_base + ((uint32_t)idx * PROG_STREAM_CHUNK_SIZE);
}

/**
 * @brief Check whether current programmer operation was aborted or USB disconnected.
 *
 * @return Non-zero if aborted.
 */
uint8_t prog_is_aborted(void)
{
    return s_prog_ctx.abort_flag;
}

/**
 * @brief Request abort of active programmer polling loops (safe from ISR or thread).
 */
void prog_do_abort(void)
{
    s_prog_ctx.abort_flag = 1U;
}

/**
 * @brief Handle USB reset/disconnect event safely from USB ISR.
 */
void prog_on_usb_reset(void)
{
    s_prog_ctx.abort_flag = 1U;
    if (s_prog_ctx.active != 0U)
    {
        /* Pure register release is ISR-safe; heap buffer is freed in thread context */
        prog_bus_release_all();
        if (s_prog_ctx.bus_mode == PROG_BUS_ISD2360)
        {
            usb_cdc_request_resume_from_isr();
        }
        app_led_set_prog_active(0U);
    }
}

/**
 * @brief Force programmer shutdown and release dynamic heap memory in thread context.
 */
void prog_force_exit(void)
{
    uint8_t prev_mode = s_prog_ctx.bus_mode;

    prog_bus_release_all();
    if (s_prog_ctx.buf_base != RT_NULL)
    {
        rt_free(s_prog_ctx.buf_base);
        s_prog_ctx.buf_base = RT_NULL;
    }
    s_prog_ctx.active = 0U;
    s_prog_ctx.bus_mode = PROG_BUS_NONE;
    s_prog_ctx.abort_flag = 0U;
    s_prog_ctx.actual_clk_hz = 0U;
    app_led_set_prog_active(0U);
    if (prev_mode == PROG_BUS_ISD2360)
    {
        usb_cdc_resume_from_prog();
    }
    dap_exit_prog_port();
}

/**
 * @brief Handle PROG_SUB_GET_INFO command.
 */
static uint32_t prog_cmd_get_info(uint8_t *resp)
{
    uint32_t caps = PROG_CAP_SPI | PROG_CAP_I2C | PROG_CAP_ISD2360 | PROG_CAP_RESET_PIN |
                    PROG_CAP_CRC32 | PROG_CAP_STREAM;

    resp[0] = PROG_SUB_GET_INFO;
    resp[1] = PROG_STATUS_OK;
    resp[2] = PROG_PROTO_VER_MAJOR;
    resp[3] = PROG_PROTO_VER_MINOR;
    __UNALIGNED_UINT32_WRITE(resp + 4, caps);
    __UNALIGNED_UINT16_WRITE(resp + 8, PROG_STREAM_CHUNK_SIZE);
    __UNALIGNED_UINT32_WRITE(resp + 10, PROG_MAX_SPI_HZ);
    return ((uint32_t)14U << 16) | 1U;
}

/**
 * @brief Handle PROG_SUB_ENTER command: claim DAP port, allocate 4 KB heap buffer, init bus.
 */
static uint32_t prog_cmd_enter(const uint8_t *req, uint8_t *resp)
{
    uint8_t bus_mode = req[1];
    uint8_t flags = req[2];
    uint32_t clk_hz = __UNALIGNED_UINT32_READ(req + 3);
    uint32_t actual_hz = 0U;

    if ((bus_mode != PROG_BUS_SPI) && (bus_mode != PROG_BUS_I2C) && (bus_mode != PROG_BUS_ISD2360))
    {
        resp[0] = PROG_SUB_ENTER;
        resp[1] = PROG_STATUS_ERR_PARAM;
        resp[2] = PROG_BUS_NONE;
        __UNALIGNED_UINT32_WRITE(resp + 3, 0U);
        return ((uint32_t)7U << 16) | 7U;
    }

    /* Cleanly re-enter if already active or recovering from prior USB disconnect */
    prog_bus_release_all();
    if ((s_prog_ctx.bus_mode == PROG_BUS_ISD2360) && (bus_mode != PROG_BUS_ISD2360))
    {
        usb_cdc_resume_from_prog();
    }
    dap_enter_prog_port();

    if (s_prog_ctx.buf_base == RT_NULL)
    {
        s_prog_ctx.buf_base = (uint8_t *)rt_malloc(PROG_BUF_TOTAL_SIZE);
        if (s_prog_ctx.buf_base == RT_NULL)
        {
            if (s_prog_ctx.bus_mode == PROG_BUS_ISD2360)
            {
                usb_cdc_resume_from_prog();
            }
            dap_exit_prog_port();
            s_prog_ctx.active = 0U;
            s_prog_ctx.bus_mode = PROG_BUS_NONE;
            resp[0] = PROG_SUB_ENTER;
            resp[1] = PROG_STATUS_ERR_NO_MEM;
            resp[2] = PROG_BUS_NONE;
            __UNALIGNED_UINT32_WRITE(resp + 3, 0U);
            return ((uint32_t)7U << 16) | 7U;
        }
    }

    s_prog_ctx.abort_flag = 0U;
    if (bus_mode == PROG_BUS_SPI)
    {
        prog_bus_spi_init(clk_hz, &actual_hz);
    }
    else if (bus_mode == PROG_BUS_I2C)
    {
        prog_bus_i2c_init(clk_hz, &actual_hz);
    }
    else
    {
        usb_cdc_suspend_for_prog();
        prog_bus_isd_init(clk_hz, &actual_hz);
    }

    if (flags & PROG_ENTER_FLAG_RST_LOW)
    {
        prog_bus_set_reset_pin(0U);
    }
    else if (flags & PROG_ENTER_FLAG_RST_HIGH)
    {
        prog_bus_set_reset_pin(1U);
    }

    s_prog_ctx.active = 1U;
    s_prog_ctx.bus_mode = bus_mode;
    s_prog_ctx.actual_clk_hz = actual_hz;
    app_led_set_prog_active(1U);

    resp[0] = PROG_SUB_ENTER;
    resp[1] = PROG_STATUS_OK;
    resp[2] = bus_mode;
    __UNALIGNED_UINT32_WRITE(resp + 3, actual_hz);
    return ((uint32_t)7U << 16) | 7U;
}

/**
 * @brief Handle PROG_SUB_EXIT command.
 */
static uint32_t prog_cmd_exit(uint8_t *resp)
{
    prog_force_exit();
    resp[0] = PROG_SUB_EXIT;
    resp[1] = PROG_STATUS_OK;
    return ((uint32_t)2U << 16) | 1U;
}

/**
 * @brief Handle PROG_SUB_SET_PIN command (control RESET open-drain or manual CS).
 */
static uint32_t prog_cmd_set_pin(const uint8_t *req, uint8_t *resp)
{
    uint8_t pin_mask = req[1];
    uint8_t pin_val = req[2];

    if (s_prog_ctx.active == 0U)
    {
        resp[0] = PROG_SUB_SET_PIN;
        resp[1] = PROG_STATUS_ERR_STATE;
        return ((uint32_t)2U << 16) | 3U;
    }

    if (pin_mask & PROG_PIN_RESET)
    {
        prog_bus_set_reset_pin((pin_val & PROG_PIN_RESET) ? 1U : 0U);
    }
    if ((pin_mask & PROG_PIN_CS) &&
        ((s_prog_ctx.bus_mode == PROG_BUS_SPI) || (s_prog_ctx.bus_mode == PROG_BUS_ISD2360)))
    {
        prog_bus_spi_cs((pin_val & PROG_PIN_CS) ? 0U : 1U);
    }

    resp[0] = PROG_SUB_SET_PIN;
    resp[1] = PROG_STATUS_OK;
    return ((uint32_t)2U << 16) | 3U;
}

/**
 * @brief Top-level ID_DAP_Vendor2 programmer command dispatcher.
 *
 * @param request      Request bytes after Vendor2 cmd_id.
 * @param response     Response bytes after Vendor2 cmd_id.
 * @param max_resp_len Maximum writable bytes in response.
 *
 * @return Packed ((resp_len << 16) | req_len) or PROG_STREAM_HANDLED.
 */
uint32_t prog_vendor_handler(const uint8_t *request, uint8_t *response, uint16_t max_resp_len)
{
    uint8_t sub_cmd = request[0];
    uint8_t group = sub_cmd & 0xF0U;

    s_prog_ctx.abort_flag = 0U;

    if (sub_cmd == PROG_SUB_GET_INFO)
    {
        return prog_cmd_get_info(response);
    }
    if (sub_cmd == PROG_SUB_ENTER)
    {
        return prog_cmd_enter(request, response);
    }
    if (sub_cmd == PROG_SUB_EXIT)
    {
        return prog_cmd_exit(response);
    }
    if (sub_cmd == PROG_SUB_SET_PIN)
    {
        return prog_cmd_set_pin(request, response);
    }

    if (s_prog_ctx.active == 0U)
    {
        if ((sub_cmd == PROG_SUB_SPI_READ_STREAM) || (sub_cmd == PROG_SUB_SPI_WRITE_STREAM))
        {
            return prog_spi_handle(sub_cmd, request, response, max_resp_len);
        }
        if ((sub_cmd == PROG_SUB_ISD_READ_STREAM) || (sub_cmd == PROG_SUB_ISD_WRITE_STREAM))
        {
            return prog_isd_handle(sub_cmd, request, response, max_resp_len);
        }
        response[0] = sub_cmd;
        response[1] = PROG_STATUS_ERR_STATE;
        return ((uint32_t)2U << 16) | 1U;
    }

    if (group == 0x10U)
    {
        if (s_prog_ctx.bus_mode != PROG_BUS_SPI)
        {
            if ((sub_cmd == PROG_SUB_SPI_READ_STREAM) || (sub_cmd == PROG_SUB_SPI_WRITE_STREAM))
            {
                static uint8_t s_err_pkt[12] __ALIGNED(4);

                s_err_pkt[0] = PROG_CMD_VENDOR_ID;
                s_err_pkt[1] = sub_cmd;
                s_err_pkt[2] = PROG_STATUS_ERR_STATE;
                __UNALIGNED_UINT32_WRITE(s_err_pkt + 3, 0U);
                __UNALIGNED_UINT32_WRITE(s_err_pkt + 7, 0U);
                (void)usb_dap_stream_write(s_err_pkt, 11U, 0U, 1000U);
                usb_dap_stream_finish();
                return PROG_STREAM_HANDLED;
            }
            response[0] = sub_cmd;
            response[1] = PROG_STATUS_ERR_STATE;
            return ((uint32_t)2U << 16) | 1U;
        }
        app_led_activity();
        return prog_spi_handle(sub_cmd, request, response, max_resp_len);
    }

    if (group == 0x20U)
    {
        if (s_prog_ctx.bus_mode != PROG_BUS_I2C)
        {
            response[0] = sub_cmd;
            response[1] = PROG_STATUS_ERR_STATE;
            return ((uint32_t)2U << 16) | 1U;
        }
        app_led_activity();
        return prog_i2c_handle(sub_cmd, request, response, max_resp_len);
    }

    if (group == 0x30U)
    {
        if (s_prog_ctx.bus_mode != PROG_BUS_ISD2360)
        {
            if ((sub_cmd == PROG_SUB_ISD_READ_STREAM) || (sub_cmd == PROG_SUB_ISD_WRITE_STREAM))
            {
                static uint8_t s_isd_err_pkt[16] __ALIGNED(4);

                s_isd_err_pkt[0] = PROG_CMD_VENDOR_ID;
                s_isd_err_pkt[1] = sub_cmd;
                s_isd_err_pkt[2] = PROG_STATUS_ERR_STATE;
                __UNALIGNED_UINT32_WRITE(s_isd_err_pkt + 3, 0U);
                __UNALIGNED_UINT32_WRITE(s_isd_err_pkt + 7, 0U);
                s_isd_err_pkt[11] = 0U;
                s_isd_err_pkt[12] = 0U;
                (void)usb_dap_stream_write(s_isd_err_pkt, 13U, 0U, 1000U);
                usb_dap_stream_finish();
                return PROG_STREAM_HANDLED;
            }
            response[0] = sub_cmd;
            response[1] = PROG_STATUS_ERR_STATE;
            return ((uint32_t)2U << 16) | 1U;
        }
        app_led_activity();
        return prog_isd_handle(sub_cmd, request, response, max_resp_len);
    }

    response[0] = sub_cmd;
    response[1] = PROG_STATUS_ERR_UNSUP;
    return ((uint32_t)2U << 16) | 1U;
}

#endif /* DAP_PROG != 0 */
