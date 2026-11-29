/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-11-29     SecondHandCoder       first version.
 */

#ifndef __CH32F205_PROG_BUS_H__
#define __CH32F205_PROG_BUS_H__

#include <stdint.h>
#include "ch32f205_dap_config.h"

#ifdef __cplusplus
extern "C" {
#endif

#if (DAP_PROG != 0)

extern void prog_bus_release_all(void);
extern void prog_bus_set_reset_pin(uint8_t high);

/* 25/95 Hardware SPI2 + DMA1 Ch4/Ch5 */
extern void prog_bus_spi_init(uint32_t clk_hz, uint32_t *actual_hz);
extern void prog_bus_spi_deinit(void);
extern void prog_bus_spi_cs(uint8_t active);
extern uint8_t prog_bus_spi_xfer_byte(uint8_t tx_byte);
extern int prog_bus_spi_xfer(const uint8_t *tx_buf, uint8_t *rx_buf, uint32_t len);

/* 24 Software bidirectional I2C (TCK=SCL, TMS=SDA) */
extern void prog_bus_i2c_init(uint32_t clk_hz, uint32_t *actual_hz);
extern void prog_bus_i2c_deinit(void);
extern void prog_bus_i2c_start(void);
extern void prog_bus_i2c_stop(void);
extern int prog_bus_i2c_write_byte(uint8_t data, uint8_t *ack);
extern uint8_t prog_bus_i2c_read_byte(uint8_t send_ack);

/* 93 Software Microwire (TMS=CS active high, TCK=SK, TDI=DI, TDO=DO) */
extern void prog_bus_mw_init(uint32_t clk_hz, uint32_t *actual_hz);
extern void prog_bus_mw_deinit(void);
extern void prog_bus_mw_cs(uint8_t high);
extern void prog_bus_mw_write_bits(uint32_t data, uint8_t nbits);
extern uint32_t prog_bus_mw_read_bits(uint8_t nbits);
extern uint8_t prog_bus_mw_read_do(void);

#endif /* DAP_PROG != 0 */

#ifdef __cplusplus
}
#endif

#endif /* __CH32F205_PROG_BUS_H__ */
