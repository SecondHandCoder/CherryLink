/*
 * Copyright (c) 2022, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef USB_CONFIG_H
#define USB_CONFIG_H

/* ================ USB common Configuration ================ */

#if defined(__BUILD_BOOT__)
#define CONFIG_USB_PRINTF(...)
#ifndef CONFIG_USB_DBG_LEVEL
#define CONFIG_USB_DBG_LEVEL (-1)
#endif
#define CONFIG_USB_ASSERT_DISABLE
#elif defined(__RTTHREAD__) && defined(DEBUG)
#include <rtthread.h>
#define CONFIG_USB_PRINTF(...) rt_kprintf(__VA_ARGS__)
#ifndef CONFIG_USB_DBG_LEVEL
#define CONFIG_USB_DBG_LEVEL USB_DBG_INFO
#endif
#define CONFIG_USB_PRINTF_COLOR_ENABLE
#else
#define CONFIG_USB_PRINTF(...)
#ifndef CONFIG_USB_DBG_LEVEL
#define CONFIG_USB_DBG_LEVEL (-1)
#endif
#define CONFIG_USB_ASSERT_DISABLE
#endif

/* data align size when use dma or use dcache */
#define CONFIG_USB_ALIGN_SIZE 4

/* attribute data into no cache ram (Cortex-M3 has no D-Cache) */
#define USB_NOCACHE_RAM_SECTION

/* use standard C library memcpy instead of per-TU inline usb_memcpy */
#define CONFIG_USB_MEMCPY_DISABLE

/* ================= USB Device Stack Configuration ================ */

#ifndef CONFIG_USBDEV_MAX_BUS
#define CONFIG_USBDEV_MAX_BUS 1
#endif

/* Ep0 in and out transfer buffer */
#ifndef CONFIG_USBDEV_REQUEST_BUFFER_LEN
#define CONFIG_USBDEV_REQUEST_BUFFER_LEN 256
#endif

/* enable advance desc register api */
#define CONFIG_USBDEV_ADVANCE_DESC

/* ---------------- CDC / MSC Class Configuration ---------------- */

#ifndef CONFIG_USBDEV_MSC_MAX_LUN
#define CONFIG_USBDEV_MSC_MAX_LUN 1
#endif

#ifndef CONFIG_USBDEV_MSC_MAX_BUFSIZE
#ifdef __BUILD_BOOT__
#define CONFIG_USBDEV_MSC_MAX_BUFSIZE 512
#else
#define CONFIG_USBDEV_MSC_MAX_BUFSIZE 4096
#endif
#endif

#ifndef CONFIG_USBDEV_MSC_MANUFACTURER_STRING
#define CONFIG_USBDEV_MSC_MANUFACTURER_STRING ""
#endif

#ifndef CONFIG_USBDEV_MSC_PRODUCT_STRING
#define CONFIG_USBDEV_MSC_PRODUCT_STRING "CherryLink SD"
#endif

#ifndef CONFIG_USBDEV_MSC_VERSION_STRING
#define CONFIG_USBDEV_MSC_VERSION_STRING "1.00"
#endif

/* move msc read & write from isr to thread (SDIO driver uses mutex/completion) */
#ifndef __BUILD_BOOT__
#define CONFIG_USBDEV_MSC_THREAD
#endif

#ifndef CONFIG_USBDEV_MSC_PRIO
#define CONFIG_USBDEV_MSC_PRIO 4
#endif

#ifndef CONFIG_USBDEV_MSC_STACKSIZE
#define CONFIG_USBDEV_MSC_STACKSIZE 768
#endif

/* ================ USB Device Port Configuration ================ */

/* Max bidirectional endpoints used (EP0..EP8 in App, EP0..EP3 in Boot) */
#ifndef USB_NUM_BIDIR_ENDPOINTS
#ifdef __BUILD_BOOT__
#define USB_NUM_BIDIR_ENDPOINTS 4
#else
#define USB_NUM_BIDIR_ENDPOINTS 9
#endif
#endif

/* Enable high-speed mode for CH32F205 USBHS PHY */
#define CONFIG_USB_HS

#ifndef usb_phyaddr2ramaddr
#define usb_phyaddr2ramaddr(addr) (addr)
#endif

#ifndef usb_ramaddr2phyaddr
#define usb_ramaddr2phyaddr(addr) (addr)
#endif

#endif
