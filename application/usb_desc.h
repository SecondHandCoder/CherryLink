/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2023-11-11     SecondHandCoder       first version.
 * 2026-11-28     SecondHandCoder       split USB descriptors out of header.
 */

#ifndef __APP_USB_DESC_H__
#define __APP_USB_DESC_H__

#include "usbd_core.h"
#include "ch32f205_dap_config.h"
#if (DAP_UART != 0)
#include "usbd_cdc.h"
#endif
#include "usb_msc.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DAP_IN_EP   0x81
#define DAP_OUT_EP  0x02

#define CDC_IN_EP   0x83
#define CDC_OUT_EP  0x04
#define CDC_INT_EP  0x85

#define MSC_IN_EP      0x86
#define MSC_OUT_EP     0x07

#define DAP_HID_IN_EP  0x88
#define DAP_HID_OUT_EP 0x08

#define USBD_VID           0x1A86
#define USBD_PID           0x0204
#define USBD_MAX_POWER     500
#define USBD_LANGID_STRING 1033

#define CMSIS_DAP_INTERFACE_SIZE       (9 + 7 + 7)
#define CMSIS_DAP_HID_REPORT_DESC_SIZE 33
#define CMSIS_DAP_HID_DESC_SIZE        (9 + 9 + 7 + 7)

#define MSC_INTF_NUM     (1 + (DAP_UART * 2))
#define DAP_HID_INTF_NUM (1 + (DAP_UART * 2) + DAP_UDISK)

#define USB_CONFIG_SIZE                                                                            \
    (9 + CMSIS_DAP_INTERFACE_SIZE + (DAP_UART * CDC_ACM_DESCRIPTOR_LEN) +                          \
     (DAP_UDISK * MSC_DESCRIPTOR_LEN) + (DAP_HID * CMSIS_DAP_HID_DESC_SIZE))
#define INTF_NUM (1 + (DAP_UART * 2) + DAP_UDISK + DAP_HID)

#ifdef CONFIG_USB_HS
#if DAP_PACKET_SIZE != 512
#error "DAP_PACKET_SIZE must be 512 in hs"
#endif
#else
#if DAP_PACKET_SIZE != 64
#error "DAP_PACKET_SIZE must be 64 in fs"
#endif
#endif

#define USBD_WINUSB_VENDOR_CODE 0x20

extern const struct usb_descriptor cmsdap_usb_desc;
extern const char *usb_desc_get_serial(void);
#if (DAP_HID != 0)
extern const uint8_t *usb_desc_get_dap_hid_report(uint32_t *len);
#endif

#ifdef __cplusplus
}
#endif

#endif /* __APP_USB_DESC_H__ */
