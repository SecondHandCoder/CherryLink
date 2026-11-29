/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-11-29     SecondHandCoder       first version.
 */

#ifndef __PROG_SPI_H__
#define __PROG_SPI_H__

#include <stdint.h>
#include "ch32f205_dap_config.h"

#ifdef __cplusplus
extern "C" {
#endif

#if (DAP_PROG != 0)

extern uint32_t prog_spi_handle(uint8_t sub_cmd,
                                const uint8_t *req,
                                uint8_t *resp,
                                uint16_t max_resp_len);

#endif /* DAP_PROG != 0 */

#ifdef __cplusplus
}
#endif

#endif /* __PROG_SPI_H__ */
