/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2023-11-11     SecondHandCoder       first version.
 * 2026-11-28     SecondHandCoder       coordinate DAP, CDC, and MSC USB interfaces.
 */

#include "usb_app.h"
#include "app_led.h"
#include "usb_desc.h"
#include "usb_dap.h"
#include "usb_cdc.h"
#if (DAP_UDISK != 0)
#include "usbd_msc.h"
#endif

#if (DAP_UDISK != 0)
static struct usbd_interface msc_intf;
#endif

/**
 * @brief Handle USB device stack lifecycle events.
 *
 * @param busid USB bus index.
 * @param event USB event type.
 */
static void usbd_event_handler(uint8_t busid, uint8_t event)
{
    (void)busid;
    switch (event)
    {
        case USBD_EVENT_RESET:
        case USBD_EVENT_DISCONNECTED:
            app_led_on_usb_reset();
            usb_dap_usb_reset();
#if (DAP_UART != 0)
            usb_cdc_usb_reset();
#endif
            break;
        case USBD_EVENT_CONFIGURED:
            usb_dap_transfer_start();
            usb_cdc_transfer_start();
            break;
        case USBD_EVENT_CONNECTED:
        case USBD_EVENT_RESUME:
        case USBD_EVENT_SUSPEND:
        case USBD_EVENT_SET_REMOTE_WAKEUP:
        case USBD_EVENT_CLR_REMOTE_WAKEUP:
        default:
            break;
    }
}

/**
 * @brief Initialize IPC primitives and worker threads for USB DAP and CDC.
 */
void usb_app_thread_init(void)
{
    usb_dap_thread_init();
    usb_cdc_thread_init();
}

/**
 * @brief Register USB descriptors, interfaces, endpoints, and start USBHS controller.
 */
void usb_app_interface_init(void)
{
    usbd_desc_register(0, &cmsdap_usb_desc);

    /* WinUSB CMSIS-DAP */
    usb_dap_register(0);

    /* CDC ACM */
#if (DAP_UART != 0)
    usb_cdc_register(0);
#endif

    /* Mass Storage Card Reader */
#if (DAP_UDISK != 0)
    usbd_add_interface(0, usbd_msc_init_intf(0, &msc_intf, MSC_OUT_EP, MSC_IN_EP));
#endif

    /* CMSIS-DAP v1 HID */
#if (DAP_HID != 0)
    usb_dap_hid_register(0);
#endif

    usbd_initialize(0, USBHS_BASE, usbd_event_handler);
}
