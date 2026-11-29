/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-11-29     SecondHandCoder       first version.
 */

#ifndef __PROG_MAIN_H__
#define __PROG_MAIN_H__

#include <stdint.h>
#include "ch32f205_dap_config.h"
#include "prog_proto.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Special return sentinel indicating the stream command already handled USB response */
#define PROG_STREAM_HANDLED 0xFFFFFFFFUL

#if (DAP_PROG != 0)

extern uint32_t prog_vendor_handler(const uint8_t *request,
                                    uint8_t *response,
                                    uint16_t max_resp_len);
extern void prog_force_exit(void);
extern void prog_do_abort(void);
extern void prog_on_usb_reset(void);
extern uint8_t prog_is_aborted(void);

/* Shared programmer context helpers for sub-modules */
extern uint8_t *prog_get_buf(uint8_t idx);
extern uint32_t prog_crc32_init(void);
extern uint32_t prog_crc32_update(uint32_t crc, const uint8_t *data, uint32_t len);
extern uint32_t prog_crc32_final(uint32_t crc);

#endif /* DAP_PROG != 0 */

#ifdef __cplusplus
}
#endif

#endif /* __PROG_MAIN_H__ */
