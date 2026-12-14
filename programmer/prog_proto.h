/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-11-29     SecondHandCoder       first version.
 */

#ifndef __PROG_PROTO_H__
#define __PROG_PROTO_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Vendor command ID multiplexed over WinUSB CMSIS-DAP channel */
#define PROG_CMD_VENDOR_ID     0x82U /* ID_DAP_Vendor2 */

#define PROG_PROTO_VER_MAJOR   1U
#define PROG_PROTO_VER_MINOR   0U

#define PROG_STREAM_CHUNK_SIZE 2048U
#define PROG_BUF_TOTAL_SIZE    4096U
#define PROG_MAX_SPI_HZ        18000000U
#define PROG_MAX_I2C_PAYLOAD   496U

/* Capability bitmask returned by PROG_SUB_GET_INFO */
#define PROG_CAP_SPI           (1U << 0)
#define PROG_CAP_I2C           (1U << 1)
#define PROG_CAP_ISD2360       (1U << 2)
#define PROG_CAP_RESET_PIN     (1U << 3)
#define PROG_CAP_CRC32         (1U << 4)
#define PROG_CAP_STREAM        (1U << 5)

/* Bus modes for PROG_SUB_ENTER */
typedef enum
{
    PROG_BUS_NONE    = 0U,
    PROG_BUS_SPI     = 1U,
    PROG_BUS_I2C     = 2U,
    PROG_BUS_ISD2360 = 3U,
} prog_bus_mode_t;

/* Sub-command IDs under ID_DAP_Vendor2 (0x82) */
typedef enum
{
    /* Control commands (0x00..0x0F) */
    PROG_SUB_GET_INFO = 0x00U,
    PROG_SUB_ENTER    = 0x01U,
    PROG_SUB_EXIT     = 0x02U,
    PROG_SUB_SET_PIN  = 0x03U,

    /* 25/95 SPI Flash & EEPROM commands (0x10..0x1F) */
    PROG_SUB_SPI_XFER         = 0x10U,
    PROG_SUB_SPI_READ_STREAM  = 0x11U,
    PROG_SUB_SPI_WRITE_STREAM = 0x12U,
    PROG_SUB_SPI_ERASE        = 0x13U,
    PROG_SUB_SPI_CRC32        = 0x14U,

    /* 24 I2C EEPROM commands (0x20..0x2F) */
    PROG_SUB_I2C_XFER  = 0x20U,
    PROG_SUB_I2C_READ  = 0x21U,
    PROG_SUB_I2C_WRITE = 0x22U,
    PROG_SUB_I2C_CRC32 = 0x23U,

    /* ISD2360 Voice IC commands (0x30..0x3F) */
    PROG_SUB_ISD_XFER         = 0x30U,
    PROG_SUB_ISD_READ_STREAM  = 0x31U,
    PROG_SUB_ISD_WRITE_STREAM = 0x32U,
    PROG_SUB_ISD_CRC32        = 0x33U,
    PROG_SUB_ISD_WAIT_STATUS  = 0x34U,
} prog_sub_cmd_t;

/* Programmer status codes */
typedef enum
{
    PROG_STATUS_OK          = 0x00U,
    PROG_STATUS_ERR_STATE   = 0x01U,
    PROG_STATUS_ERR_PARAM   = 0x02U,
    PROG_STATUS_ERR_NO_MEM  = 0x03U,
    PROG_STATUS_ERR_TIMEOUT = 0x04U,
    PROG_STATUS_ERR_NACK    = 0x05U,
    PROG_STATUS_ERR_ABORT   = 0x06U,
    PROG_STATUS_ERR_USB     = 0x07U,
    PROG_STATUS_ERR_UNSUP   = 0x08U,
    PROG_STATUS_ERR_CHIP    = 0x09U,
} prog_status_t;

/* Pin control flags for PROG_SUB_SET_PIN */
#define PROG_PIN_RESET (1U << 0) /* Target RESET (open-drain Q1) */
#define PROG_PIN_CS    (1U << 1) /* Manual CS pin (TMS) */

/* Transfer flags */
#define PROG_SPI_FLAG_KEEP_CS    (1U << 0)
#define PROG_ENTER_FLAG_RST_LOW  (1U << 0)
#define PROG_ENTER_FLAG_RST_HIGH (1U << 1)

/* ISD2360 transfer and stream flags */
#define PROG_ISD_FLAG_KEEP_CS        (1U << 0)
#define PROG_ISD_FLAG_WAIT_RDY       (1U << 1)
#define PROG_ISD_FLAG_FLOW_DELAY     (1U << 2)
#define PROG_ISD_FLAG_CHECK_MISO_INT (1U << 3)

#ifdef __cplusplus
}
#endif

#endif /* __PROG_PROTO_H__ */
