/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2023-11-11     SecondHandCoder       first version.
 * 2026-11-28     SecondHandCoder       move application USB descriptors into C source.
 */

#include "usb_desc.h"
#include "ch32f205_memory.h"

#define USBD_BULK_ENABLE   1
#define USBD_WINUSB_ENABLE 1

/* WinUSB Microsoft OS 2.0 descriptor sizes */
#define WINUSB_DESCRIPTOR_SET_HEADER_SIZE  10
#define WINUSB_FUNCTION_SUBSET_HEADER_SIZE 8
#define WINUSB_FEATURE_COMPATIBLE_ID_SIZE  20

#if (DAP_UART != 0)
#define FUNCTION_SUBSET_LEN 160
#else
#define FUNCTION_SUBSET_LEN 152
#endif
#define DEVICE_INTERFACE_GUIDS_FEATURE_LEN 132

#define USBD_WINUSB_DESC_SET_LEN                                                                   \
    (WINUSB_DESCRIPTOR_SET_HEADER_SIZE + USBD_BULK_ENABLE * FUNCTION_SUBSET_LEN)

static __ALIGN_BEGIN const uint8_t USBD_WinUSBDescriptorSetDescriptor[] = {
    WBVAL(WINUSB_DESCRIPTOR_SET_HEADER_SIZE),  /* wLength */
    WBVAL(WINUSB_SET_HEADER_DESCRIPTOR_TYPE),  /* wDescriptorType */
    0x00, 0x00, 0x03, 0x06, /* >= Win 8.1 */   /* dwWindowsVersion */
    WBVAL(USBD_WINUSB_DESC_SET_LEN),           /* wDescriptorSetTotalLength */
#if USBD_BULK_ENABLE
#if (DAP_UART != 0)
    WBVAL(WINUSB_FUNCTION_SUBSET_HEADER_SIZE), /* wLength */
    WBVAL(WINUSB_SUBSET_HEADER_FUNCTION_TYPE), /* wDescriptorType */
    0,                                         /* bFirstInterface USBD_BULK_IF_NUM */
    0,                                         /* bReserved */
    WBVAL(FUNCTION_SUBSET_LEN),                /* wSubsetLength */
#endif
    WBVAL(WINUSB_FEATURE_COMPATIBLE_ID_SIZE),  /* wLength */
    WBVAL(WINUSB_FEATURE_COMPATIBLE_ID_TYPE),  /* wDescriptorType */
    'W', 'I', 'N', 'U', 'S', 'B', 0, 0,        /* CompatibleId */
    0, 0, 0, 0, 0, 0, 0, 0,                    /* SubCompatibleId */
    WBVAL(DEVICE_INTERFACE_GUIDS_FEATURE_LEN), /* wLength */
    WBVAL(WINUSB_FEATURE_REG_PROPERTY_TYPE),   /* wDescriptorType */
    WBVAL(WINUSB_PROP_DATA_TYPE_REG_MULTI_SZ), /* wPropertyDataType */
    WBVAL(42),                                 /* wPropertyNameLength */
    'D', 0, 'e', 0, 'v', 0, 'i', 0, 'c', 0, 'e', 0,
    'I', 0, 'n', 0, 't', 0, 'e', 0, 'r', 0, 'f', 0, 'a', 0, 'c', 0, 'e', 0,
    'G', 0, 'U', 0, 'I', 0, 'D', 0, 's', 0, 0, 0,
    WBVAL(80),                                 /* wPropertyDataLength */
    '{', 0,
    'C', 0, 'D', 0, 'B', 0, '3', 0, 'B', 0, '5', 0, 'A', 0, 'D', 0, '-', 0,
    '2', 0, '9', 0, '3', 0, 'B', 0, '-', 0,
    '4', 0, '6', 0, '6', 0, '3', 0, '-', 0,
    'A', 0, 'A', 0, '3', 0, '6', 0, '-', 0,
    '1', 0, 'A', 0, 'A', 0, 'E', 0, '4', 0, '6', 0, '4', 0, '6', 0,
    '3', 0, '7', 0, '7', 0, '6', 0,
    '}', 0, 0, 0, 0, 0
#endif
};

_Static_assert(sizeof(USBD_WinUSBDescriptorSetDescriptor) == USBD_WINUSB_DESC_SET_LEN,
               "App WinUSB descriptor length mismatch");

#define USBD_WINUSB_DESC_LEN   28
#define USBD_BOS_WTOTALLENGTH  (0x05 + USBD_WINUSB_DESC_LEN * USBD_WINUSB_ENABLE)

static __ALIGN_BEGIN const uint8_t USBD_BinaryObjectStoreDescriptor[] = {
    0x05,                           /* bLength */
    0x0f,                           /* bDescriptorType */
    WBVAL(USBD_BOS_WTOTALLENGTH),   /* wTotalLength */
    USBD_WINUSB_ENABLE,             /* bNumDeviceCaps */
#if (USBD_WINUSB_ENABLE)
    USBD_WINUSB_DESC_LEN,           /* bLength */
    0x10,                           /* bDescriptorType */
    USB_DEVICE_CAPABILITY_PLATFORM, /* bDevCapabilityType */
    0x00,                           /* bReserved */
    0xDF, 0x60, 0xDD, 0xD8,         /* PlatformCapabilityUUID */
    0x89, 0x45, 0xC7, 0x4C,
    0x9C, 0xD2, 0x65, 0x9D,
    0x9E, 0x64, 0x8A, 0x9F,
    0x00, 0x00, 0x03, 0x06,         /* >= Win 8.1 */
    WBVAL(USBD_WINUSB_DESC_SET_LEN),/* wDescriptorSetTotalLength */
    USBD_WINUSB_VENDOR_CODE,        /* bVendorCode */
    0,                              /* bAltEnumCode */
#endif
};

/* Device descriptor (18 bytes) */
static const uint8_t device_desc[] = {
    USB_DEVICE_DESCRIPTOR_INIT(USB_2_1, 0xEF, 0x02, 0x01, USBD_VID, USBD_PID, 0x0100, 0x01)
};

/* Device Qualifier descriptor (10 bytes) - required for USB 2.1 high-speed */
static const uint8_t device_qualifier_desc[] = {
    USB_DEVICE_QUALIFIER_DESCRIPTOR_INIT(USB_2_1, 0xEF, 0x02, 0x01, 0x01)
};

/* Config descriptor (config + interface + endpoints) */
static const uint8_t config_desc[] = {
    USB_CONFIG_DESCRIPTOR_INIT(USB_CONFIG_SIZE, INTF_NUM, 0x01, USB_CONFIG_BUS_POWERED,
                               USBD_MAX_POWER),
    USB_INTERFACE_DESCRIPTOR_INIT(0x00, 0x00, 0x02, 0xFF, 0x00, 0x00, 0x02),
    USB_ENDPOINT_DESCRIPTOR_INIT(DAP_OUT_EP, USB_ENDPOINT_TYPE_BULK, DAP_PACKET_SIZE, 0x00),
    USB_ENDPOINT_DESCRIPTOR_INIT(DAP_IN_EP, USB_ENDPOINT_TYPE_BULK, DAP_PACKET_SIZE, 0x00),
#if (DAP_UART != 0)
    CDC_ACM_DESCRIPTOR_INIT(0x01, CDC_INT_EP, CDC_OUT_EP, CDC_IN_EP, DAP_PACKET_SIZE, 0x00),
#endif
#if (DAP_UDISK != 0)
    MSC_DESCRIPTOR_INIT(0x03, MSC_OUT_EP, MSC_IN_EP, DAP_PACKET_SIZE, 0x00),
#endif
};

/*
 * A high-speed capable device must also describe its full-speed operation.
 * This descriptor is returned in response to GET_DESCRIPTOR(OTHER_SPEED).
 */
static const uint8_t other_speed_config_desc[] = {
    USB_OTHER_SPEED_CONFIG_DESCRIPTOR_INIT(USB_CONFIG_SIZE, INTF_NUM, 0x01, USB_CONFIG_BUS_POWERED,
                                           USBD_MAX_POWER),
    USB_INTERFACE_DESCRIPTOR_INIT(0x00, 0x00, 0x02, 0xFF, 0x00, 0x00, 0x02),
    USB_ENDPOINT_DESCRIPTOR_INIT(DAP_OUT_EP, USB_ENDPOINT_TYPE_BULK, 64, 0x00),
    USB_ENDPOINT_DESCRIPTOR_INIT(DAP_IN_EP, USB_ENDPOINT_TYPE_BULK, 64, 0x00),
#if (DAP_UART != 0)
    CDC_ACM_DESCRIPTOR_INIT(0x01, CDC_INT_EP, CDC_OUT_EP, CDC_IN_EP, 64, 0x00),
#endif
#if (DAP_UDISK != 0)
    MSC_DESCRIPTOR_INIT(0x03, MSC_OUT_EP, MSC_IN_EP, 64, 0x00),
#endif
};

/* String descriptors */
static const uint8_t langid_desc[] = {
    0x09, 0x04 /* LANGID = 0x0409 (English) */
};

static const char string1_desc[] = "SecondHandCoder";
static const char string2_desc[] = "CherryLink CMSIS-DAP";
static char s_serial_str[25];

/**
 * @brief Return 24-character uppercase hex USB serial number derived from 96-bit MCU UID.
 *
 * @return Pointer to NUL-terminated 24-character serial string.
 */
const char *usb_desc_get_serial(void)
{
    static const char hex_tbl[] = "0123456789ABCDEF";

    if (s_serial_str[0] == '\0')
    {
        const volatile uint32_t *uid = (const volatile uint32_t *)CHIP_UID_BASE;
        uint8_t pos = 0U;

        for (int8_t w = 2; w >= 0; w--)
        {
            uint32_t val = uid[w];
            for (int8_t shift = 28; shift >= 0; shift -= 4)
            {
                s_serial_str[pos++] = hex_tbl[(val >> shift) & 0x0FU];
            }
        }
        s_serial_str[pos] = '\0';
    }
    return s_serial_str;
}

static const struct usb_msosv2_descriptor msosv2_desc = {
    .vendor_code = USBD_WINUSB_VENDOR_CODE,
    .compat_id = (uint8_t *)&USBD_WinUSBDescriptorSetDescriptor[0],
    .compat_id_len = USBD_WINUSB_DESC_SET_LEN,
};

static const struct usb_bos_descriptor bos_desc = {
    .string = (uint8_t *)&USBD_BinaryObjectStoreDescriptor[0],
    .string_len = USBD_BOS_WTOTALLENGTH,
};

/**
 * @brief Return the USB device descriptor.
 *
 * @param speed Current USB bus speed.
 *
 * @return Pointer to device descriptor.
 */
static const uint8_t *device_descriptor_callback(uint8_t speed)
{
    (void)speed;
    return device_desc;
}

/**
 * @brief Return the USB configuration descriptor.
 *
 * @param speed Current USB bus speed.
 *
 * @return Pointer to configuration descriptor.
 */
static const uint8_t *config_descriptor_callback(uint8_t speed)
{
    (void)speed;
    return config_desc;
}

/**
 * @brief Return the requested USB string descriptor.
 *
 * @param speed Current USB bus speed.
 * @param index String descriptor index.
 *
 * @return Pointer to string descriptor, or NULL if unsupported.
 */
static const char *string_descriptor_callback(uint8_t speed, uint8_t index)
{
    (void)speed;
    switch (index)
    {
        case 0:
            return (const char *)langid_desc;
        case 1:
            return (const char *)string1_desc;
        case 2:
            return (const char *)string2_desc;
        case 3:
            return usb_desc_get_serial();
        default:
            return NULL;
    }
}

/**
 * @brief Return the USB device qualifier descriptor for HS/FS operation.
 *
 * @param speed Current USB bus speed.
 *
 * @return Pointer to device qualifier descriptor.
 */
static const uint8_t *device_qualifier_callback(uint8_t speed)
{
    (void)speed;
    return device_qualifier_desc;
}

/**
 * @brief Return the other-speed (full-speed) configuration descriptor.
 *
 * @param speed Current USB bus speed.
 *
 * @return Pointer to other-speed configuration descriptor.
 */
static const uint8_t *other_speed_descriptor_callback(uint8_t speed)
{
    (void)speed;
    return other_speed_config_desc;
}

const struct usb_descriptor cmsdap_usb_desc = {
    .device_descriptor_callback = device_descriptor_callback,
    .config_descriptor_callback = config_descriptor_callback,
    .device_quality_descriptor_callback = device_qualifier_callback,
    .other_speed_descriptor_callback = other_speed_descriptor_callback,
    .string_descriptor_callback = string_descriptor_callback,
    .msosv1_descriptor = NULL,
    .msosv2_descriptor = &msosv2_desc,
    .webusb_url_descriptor = NULL,
    .bos_descriptor = &bos_desc,
};
