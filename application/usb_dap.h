/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-11-28     SecondHandCoder       split DAP USB endpoints and threads.
 */

#ifndef __APP_USB_DAP_H__
#define __APP_USB_DAP_H__

#include <stdint.h>
#include "ch32f205_dap_config.h"

#ifdef __cplusplus
extern "C" {
#endif

extern void usb_dap_register(uint8_t busid);
#if (DAP_HID != 0)
extern void usb_dap_hid_register(uint8_t busid);
#endif
extern void usb_dap_thread_init(void);
extern void usb_dap_transfer_start(void);
extern void usb_dap_usb_reset(void);

#if (DAP_PROG != 0)
extern int usb_dap_stream_write_start(const uint8_t *buf, uint32_t len, uint8_t send_zlp);
extern int usb_dap_stream_write_wait(uint32_t timeout_ms);
extern int usb_dap_stream_write(const uint8_t *buf,
                                uint32_t len,
                                uint8_t send_zlp,
                                uint32_t timeout_ms);
extern int usb_dap_stream_read_start(uint8_t *buf, uint32_t max_len);
extern int usb_dap_stream_read_wait(uint32_t *actual_len, uint32_t timeout_ms);
extern int usb_dap_stream_read(uint8_t *buf,
                               uint32_t max_len,
                               uint32_t *actual_len,
                               uint32_t timeout_ms);
extern void usb_dap_stream_finish(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* __APP_USB_DAP_H__ */
