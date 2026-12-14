/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-12-14     SecondHandCoder       unified application LED status and activity manager.
 */

#ifndef __APP_LED_H__
#define __APP_LED_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

extern void app_led_init(void);
extern void app_led_set_dap_connected(uint8_t connected);
extern void app_led_set_dap_running(uint8_t running);
extern void app_led_set_prog_active(uint8_t active);
extern void app_led_activity(void);
extern void app_led_on_usb_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_LED_H__ */
