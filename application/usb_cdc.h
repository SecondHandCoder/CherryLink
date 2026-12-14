/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-11-28     SecondHandCoder       split CDC ACM bridge out of usb_main.
 */

#ifndef __APP_USB_CDC_H__
#define __APP_USB_CDC_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

extern void usb_cdc_register(uint8_t busid);
extern void usb_cdc_thread_init(void);
extern void usb_cdc_dma_init(void);
extern void usb_cdc_transfer_start(void);
extern void usb_cdc_usb_reset(void);
extern void usb_cdc_suspend_for_prog(void);
extern void usb_cdc_resume_from_prog(void);
extern void usb_cdc_request_resume_from_isr(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_USB_CDC_H__ */
