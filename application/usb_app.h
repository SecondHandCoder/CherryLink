/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-11-28     SecondHandCoder       split USB application coordination module.
 */

#ifndef __APP_USB_APP_H__
#define __APP_USB_APP_H__

#ifdef __cplusplus
extern "C" {
#endif

extern void usb_app_thread_init(void);
extern void usb_app_interface_init(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_USB_APP_H__ */
