/*
 * Copyright (c) 2006-2023, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2023-11-11     SecondHandCoder       first version.
 */

#include "usb_app.h"
#include "app_led.h"
#include "usb_cdc.h"
#include "dap_main.h"
#include "rtthread.h"
#include "ch32f205_dap.h"
#include "ch32f205_watchdog.h"
#include "usb_sdcard.h"

/**
 * @brief Initialize dap module USB and serial
 *
 * @param none
 *
 * @return RT_EOK
 */
int main(void)
{
    dap_init();
    app_led_init();
    usb_app_thread_init();
    usb_sdcard_preinit();
    usb_cdc_dma_init();
    usb_app_interface_init();
    usb_sdcard_init();
    dap_iwatchdog_init();
    rt_thread_idle_sethook(dap_iwdg_reload);

    return RT_EOK;
}
