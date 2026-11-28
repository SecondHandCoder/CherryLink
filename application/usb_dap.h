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

#ifdef __cplusplus
extern "C" {
#endif

extern void usb_dap_register(uint8_t busid);
extern void usb_dap_thread_init(void);
extern void usb_dap_transfer_start(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_USB_DAP_H__ */
