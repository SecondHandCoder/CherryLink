/*
 * Copyright (c) 2006-2023, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2023-11-22     SecondHandCoder       first version.
 */

#include "boot_usb.h"
#include "ch32f205_config.h"
#include "ch32f205_dap_config.h"
#include "ch32f205_crc.h"
#include "ch32f205_flash.h"
#include "usbd_core.h"

#define DAP_IN_EP  0x81
#define DAP_OUT_EP 0x02

#define USBD_VID           0x1A86
#define USBD_PID           0x0204
#define USBD_MAX_POWER     500
#define USBD_LANGID_STRING 1033

#define CMSIS_DAP_INTERFACE_SIZE (9 + 7 + 7)
#define USB_CONFIG_SIZE          (9 + CMSIS_DAP_INTERFACE_SIZE)
#define INTF_NUM                 1

#define USBD_WINUSB_VENDOR_CODE            0x20
#define USBD_BULK_ENABLE                   1
#define USBD_WINUSB_ENABLE                 1
#define WINUSB_DESCRIPTOR_SET_HEADER_SIZE  10
#define WINUSB_FEATURE_COMPATIBLE_ID_SIZE  20
#define FUNCTION_SUBSET_LEN                152
#define DEVICE_INTERFACE_GUIDS_FEATURE_LEN 132
#define USBD_WINUSB_DESC_SET_LEN                                                                   \
    (WINUSB_DESCRIPTOR_SET_HEADER_SIZE + USBD_BULK_ENABLE * FUNCTION_SUBSET_LEN)
#define USBD_WINUSB_DESC_LEN  28
#define USBD_BOS_WTOTALLENGTH (0x05 + USBD_WINUSB_DESC_LEN * USBD_WINUSB_ENABLE)


#define BOOT_USB_WAIT_FOREVER                                           (-1)
#define BOOT_USB_REVE_WAIT_TIME                                         (0x00400000)
#define BOOT_USB_SEND_WAIT_TIME                                         (0x00400000)
#define BOOT_FLASH_WRITE_WAIT_TIME                                      (0x5)

#define BOOT_CMD_SEND_PAGE_SIZE                                         (0x10)
#define BOOT_CMD_REVE_PAGE_SIZE                                         (0x11)
#define BOOT_CMD_FIRMWARE_DATA                                          (0x21)
#define BOOT_CMD_FIRMWARE_DATA_REPLY                                    (0x20)
#define BOOT_CMD_CRC_SEND                                               (0x30)
#define BOOT_CMD_ABORT                                                  (0x40)
#define BOOT_CMD_ABORT_REPLY                                            (0x41)

/* FLASH write data info (keep page_cur_buffer 4-byte aligned for uint32_t* flash APIs) */
typedef struct
{
    uint8_t page_cur_buffer[CHIP_FLASH_PAGE_SIZE] __ALIGNED(4);         /* FLASH current write buffer */
    uint16_t page_cur_page;                                             /* FLASH current write page */
    uint16_t page_cur_index;                                            /* FLASH current write page data package index */
    uint16_t page_cur_point;                                            /* FLASH current write buffer point */
} flash_write_info_t;

/* Transmission message info */
typedef struct
{
    uint8_t type;                                                       /* CMD code */
    union
    {
        uint8_t byte;
        struct
        {
            uint8_t ack                         :1;                     /* The lower computer responds to the execution status of the upper computer's current command */
            uint8_t page_index_start            :1;                     /* Current page first data package */
            uint8_t page_index_end              :1;                     /* Current page last data package */
            uint8_t page_num_end                :1;                     /* Current page is last page, data transmission completed*/
            uint8_t page_unmatched              :1;                     /* Current page num is unmatched */
            uint8_t page_index_unmatched        :1;                     /* Current page data package index is unmatched */
            uint8_t page_subcontracting_miss    :1;                     /* Current page data is not enough */
            uint8_t crc_unmatched               :1;                     /* CRC value is unmatched */
        } bits;
    } request;                                                          /* Communication status information */
    uint16_t value;                                                     /* Value, page num when transmission data */
    uint16_t index;                                                     /* Index, page package index when transmission data */
    uint16_t length;                                                    /* Effective data length for this transmission */
} __PACKED message_header_t;
/* Transmission data package */
typedef struct
{
    message_header_t message_header;                                    /* Data package header */
    uint8_t message_data[DAP_PACKET_SIZE - sizeof(message_header_t)];   /* Transmission data */
} __PACKED message_packet_t;

static volatile uint8_t usb_is_ok = false;
static volatile int32_t usb_wait_cnt = 0;
static volatile uint8_t flash_erased = 0U;
static volatile boot_main_state_t boot_main_state;
static flash_write_info_t flash_write_info;
static USB_MEM_ALIGNX message_packet_t rece_message_packert;
static USB_MEM_ALIGNX message_packet_t send_message_packert;
static char boot_serial_str[25];
struct usbd_interface dap_intf;

static void boot_out_callback(uint8_t busid, uint8_t ep, uint32_t nbytes);
static void boot_in_callback(uint8_t busid, uint8_t ep, uint32_t nbytes);

static struct usbd_endpoint boot_out_ep =
{
    .ep_addr = DAP_OUT_EP,
    .ep_cb = boot_out_callback
};

static struct usbd_endpoint boot_in_ep =
{
    .ep_addr = DAP_IN_EP,
    .ep_cb = boot_in_callback
};

static __ALIGN_BEGIN const uint8_t USBD_WinUSBDescriptorSetDescriptor[] = {
    WBVAL(WINUSB_DESCRIPTOR_SET_HEADER_SIZE),  /* wLength */
    WBVAL(WINUSB_SET_HEADER_DESCRIPTOR_TYPE),  /* wDescriptorType */
    0x00, 0x00, 0x03, 0x06, /* >= Win 8.1 */   /* dwWindowsVersion */
    WBVAL(USBD_WINUSB_DESC_SET_LEN),           /* wDescriptorSetTotalLength */
#if USBD_BULK_ENABLE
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
               "Boot WinUSB descriptor length mismatch");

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

static const uint8_t boot_device_desc[] = {
    USB_DEVICE_DESCRIPTOR_INIT(USB_2_1, 0xEF, 0x02, 0x01, USBD_VID, USBD_PID, 0x0101, 0x01)
};

static const uint8_t boot_device_qualifier_desc[] = {
    USB_DEVICE_QUALIFIER_DESCRIPTOR_INIT(USB_2_1, 0xEF, 0x02, 0x01, 0x01)
};

static const uint8_t boot_config_desc[] = {
    USB_CONFIG_DESCRIPTOR_INIT(USB_CONFIG_SIZE, INTF_NUM, 0x01, USB_CONFIG_BUS_POWERED,
                               USBD_MAX_POWER),
    USB_INTERFACE_DESCRIPTOR_INIT(0x00, 0x00, 0x02, 0xFF, 0x00, 0x00, 0x02),
    USB_ENDPOINT_DESCRIPTOR_INIT(DAP_OUT_EP, USB_ENDPOINT_TYPE_BULK, DAP_PACKET_SIZE, 0x00),
    USB_ENDPOINT_DESCRIPTOR_INIT(DAP_IN_EP, USB_ENDPOINT_TYPE_BULK, DAP_PACKET_SIZE, 0x00),
};

static const uint8_t boot_other_speed_config_desc[] = {
    USB_OTHER_SPEED_CONFIG_DESCRIPTOR_INIT(USB_CONFIG_SIZE, INTF_NUM, 0x01, USB_CONFIG_BUS_POWERED,
                                           USBD_MAX_POWER),
    USB_INTERFACE_DESCRIPTOR_INIT(0x00, 0x00, 0x02, 0xFF, 0x00, 0x00, 0x02),
    USB_ENDPOINT_DESCRIPTOR_INIT(DAP_OUT_EP, USB_ENDPOINT_TYPE_BULK, 64, 0x00),
    USB_ENDPOINT_DESCRIPTOR_INIT(DAP_IN_EP, USB_ENDPOINT_TYPE_BULK, 64, 0x00),
};

static const uint8_t boot_langid_desc[] = {0x09, 0x04};
static const char boot_string1_desc[] = "SecondHandCoder";
static const char boot_string2_desc[] = "CherryLink Boot CMSIS-DAP";

/**
 * @brief Format 96-bit MCU unique ID into a 24-char uppercase hex USB serial string.
 *
 * @param out Destination buffer of at least 25 bytes.
 */
static void boot_format_uid_serial(char out[25])
{
    static const char hex_tbl[] = "0123456789ABCDEF";
    const volatile uint32_t *uid = (const volatile uint32_t *)CHIP_UID_BASE;
    uint8_t pos = 0U;

    for (int8_t w = 2; w >= 0; w--)
    {
        uint32_t val = uid[w];
        for (int8_t shift = 28; shift >= 0; shift -= 4)
        {
            out[pos++] = hex_tbl[(val >> shift) & 0x0FU];
        }
    }
    out[pos] = '\0';
}

static const struct usb_msosv2_descriptor boot_msosv2_desc = {
    .vendor_code = USBD_WINUSB_VENDOR_CODE,
    .compat_id = (uint8_t *)&USBD_WinUSBDescriptorSetDescriptor[0],
    .compat_id_len = USBD_WINUSB_DESC_SET_LEN,
};

static const struct usb_bos_descriptor boot_bos_desc = {
    .string = (uint8_t *)&USBD_BinaryObjectStoreDescriptor[0],
    .string_len = USBD_BOS_WTOTALLENGTH,
};

static const uint8_t *boot_device_descriptor_callback(uint8_t speed)
{
    (void)speed;
    return boot_device_desc;
}

static const uint8_t *boot_config_descriptor_callback(uint8_t speed)
{
    (void)speed;
    return boot_config_desc;
}

static const uint8_t *boot_device_qualifier_callback(uint8_t speed)
{
    (void)speed;
    return boot_device_qualifier_desc;
}

static const uint8_t *boot_other_speed_descriptor_callback(uint8_t speed)
{
    (void)speed;
    return boot_other_speed_config_desc;
}

static const char *boot_string_descriptor_callback(uint8_t speed, uint8_t index)
{
    (void)speed;
    switch (index)
    {
        case 0:
            return (const char *)boot_langid_desc;
        case 1:
            return boot_string1_desc;
        case 2:
            return boot_string2_desc;
        case 3:
            return boot_serial_str;
        default:
            return NULL;
    }
}

static const struct usb_descriptor boot_usb_desc = {
    .device_descriptor_callback = boot_device_descriptor_callback,
    .config_descriptor_callback = boot_config_descriptor_callback,
    .device_quality_descriptor_callback = boot_device_qualifier_callback,
    .other_speed_descriptor_callback = boot_other_speed_descriptor_callback,
    .string_descriptor_callback = boot_string_descriptor_callback,
    .msosv1_descriptor = NULL,
    .msosv2_descriptor = &boot_msosv2_desc,
    .webusb_url_descriptor = NULL,
    .bos_descriptor = &boot_bos_desc,
};


/**
 * @brief USB boot has data requests.
 *
 * @param ep            USB endpoint.
 * @param nbytes        The size of the data request.
 *
 * @return None.
 */
static void boot_out_callback(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    (void)busid;
    if(boot_main_state == BOOT_REVE_WAIT)
    {   
        if (rece_message_packert.message_header.type == BOOT_CMD_FIRMWARE_DATA)
        {
            /* Last package CRC verification */
            if (rece_message_packert.message_header.request.bits.page_num_end == 1)
            {
                boot_main_state = BOOT_CRC_VERIFICATION;
                return;
            }
            send_message_packert.message_header.type = BOOT_CMD_FIRMWARE_DATA_REPLY;
            send_message_packert.message_header.request.byte = 0;
            boot_main_state = BOOT_SEND_REPLY;

            /* One page packet is not the first packet */
            if (rece_message_packert.message_header.request.bits.page_index_start == 0)
            {
                /* The packet num does not match */
                if (flash_write_info.page_cur_page != rece_message_packert.message_header.value)
                    send_message_packert.message_header.request.bits.page_unmatched = 1;
                /* The packet index does not match */
                if ((flash_write_info.page_cur_index + 1) !=
                    rece_message_packert.message_header.index)
                    send_message_packert.message_header.request.bits.page_index_unmatched = 1;

                if (send_message_packert.message_header.request.byte != 0U)
                {
                    /* Request to retransmit the current subcontracting */
                    send_message_packert.message_header.value = flash_write_info.page_cur_page;
                    send_message_packert.message_header.index = flash_write_info.page_cur_index;
                    send_message_packert.message_header.length = 0;
                    return;
                }
            }

            /* First packet of one page data package */
            if (rece_message_packert.message_header.request.bits.page_index_start == 1)
            {
                flash_write_info.page_cur_point = 0;
                flash_write_info.page_cur_index = 0;
            }

            flash_write_info.page_cur_page = rece_message_packert.message_header.value;
            flash_write_info.page_cur_index = rece_message_packert.message_header.index;
            send_message_packert.message_header.value = flash_write_info.page_cur_page;

            uint16_t payload_avail = (nbytes > sizeof(message_header_t))
                                         ? (uint16_t)(nbytes - sizeof(message_header_t))
                                         : 0U;
            uint16_t copy_len = (payload_avail < rece_message_packert.message_header.length)
                                    ? payload_avail
                                    : rece_message_packert.message_header.length;

            if (((uint32_t)flash_write_info.page_cur_point + copy_len) > CHIP_FLASH_PAGE_SIZE)
            {
                send_message_packert.message_header.request.bits.page_subcontracting_miss = 1;
                send_message_packert.message_header.length = 0;
                return;
            }

            for (uint16_t i = 0; i < copy_len; i++)
            {
                flash_write_info.page_cur_buffer[flash_write_info.page_cur_point++] =
                    rece_message_packert.message_data[i];
            }
            send_message_packert.message_header.length = copy_len;

            /* Last packet of one page data package, start to write to flash. 
             * After write completion send the current packet receiving completion information
             */
            if (rece_message_packert.message_header.request.bits.page_index_end == 1)
            {
                if (flash_write_info.page_cur_point == CHIP_FLASH_PAGE_SIZE)
                {
                    send_message_packert.message_header.request.bits.ack = 1;
                    boot_main_state = BOOT_WRITE_FLASH;
                }    
                else
                {
                    send_message_packert.message_header.request.bits.page_subcontracting_miss = 1;
                }    
            }    
            /* One page packet is not the last packet,
             * directly send the current packet receiving completion information
             */
            else
            {
                send_message_packert.message_header.request.bits.ack = 1;
                boot_main_state = BOOT_SEND_REPLY;
            }    
        }
        else if (rece_message_packert.message_header.type == BOOT_CMD_REVE_PAGE_SIZE)
        {
            boot_main_state = BOOT_SEND_PAGE_SIZE;
        }
        else if (rece_message_packert.message_header.type == BOOT_CMD_ABORT)
        {
            send_message_packert.message_header.type = BOOT_CMD_ABORT_REPLY;
            send_message_packert.message_header.request.byte = 0U;
            send_message_packert.message_header.value = 0U;
            send_message_packert.message_header.index = 0U;
            send_message_packert.message_header.length = 0U;
            if ((flash_erased == 0U) &&
                ((*(__IO uint32_t *)CHIP_APP_START) == CHIP_SRAM_END))
            {
                send_message_packert.message_header.request.bits.ack = 1U;
            }
            boot_main_state = BOOT_SEND_REPLY;
        }
    }
}

/**
 * @brief USB boot has data response.
 *
 * @param ep            USB endpoint.
 * @param nbytes        The size of the data response.
 *
 * @return None.
 */
static void boot_in_callback(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    (void)busid;
    if (((nbytes % DAP_PACKET_SIZE) == 0) && (nbytes))
    {
        /* send zlp */
        usbd_ep_start_write(busid, DAP_IN_EP, NULL, 0);
    }
    else
    {
        if (boot_main_state == BOOT_SEND_WAIT)
        {
            if (send_message_packert.message_header.type == BOOT_CMD_CRC_SEND)
            {
                if (send_message_packert.message_header.request.bits.crc_unmatched == 1)
                    boot_main_state = BOOT_TIMEOUT;
                else
                    boot_main_state = BOOT_END;    
            }
            else if (send_message_packert.message_header.type == BOOT_CMD_ABORT_REPLY)
            {
                if (send_message_packert.message_header.request.bits.ack == 1U)
                    boot_main_state = BOOT_END;
                else
                {
                    boot_main_state = BOOT_REVE_WAIT;
                    usb_wait_cnt = BOOT_USB_WAIT_FOREVER;
                }
            }
            else
            {
                boot_main_state = BOOT_REVE_WAIT;
                usb_wait_cnt = BOOT_USB_REVE_WAIT_TIME;
            }    
        }    
    }
}

/**
 * @brief USB update data init.
 *
 * @return None.
 */
static void usb_data_init(void)
{
    boot_main_state = BOOT_IDLE;
    usb_wait_cnt = BOOT_USB_WAIT_FOREVER;
    memset(&flash_write_info, 0, sizeof(flash_write_info_t));
    memset(&rece_message_packert, 0, sizeof(message_packet_t));
    memset(&send_message_packert, 0, sizeof(message_packet_t));
}

/**
 * @brief USB init complete.
 *
 * @return None.
 */
static void usb_transfer_start(void)
{
    usb_data_init();
    usb_is_ok = true;
}

/**
 * @brief Bootloader USB device event handler.
 *
 * @param busid USB bus index.
 * @param event USB device event.
 */
static void boot_usbd_event_handler(uint8_t busid, uint8_t event)
{
    (void)busid;
    if (event == USBD_EVENT_CONFIGURED)
    {
        usb_transfer_start();
    }
}

/**
 * @brief USB descriptor interface endpoints init.
 *
 * @return None.
 */
void usb_interface_init(void)
{
    usb_is_ok = false;
    boot_format_uid_serial(boot_serial_str);
    usbd_desc_register(0, &boot_usb_desc);

    /*!< winusb */
    usbd_add_interface(0, &dap_intf);
    usbd_add_endpoint(0, &boot_out_ep);
    usbd_add_endpoint(0, &boot_in_ep);
       
    usbd_initialize(0, USBHS_BASE, boot_usbd_event_handler);
}

/**
 * @brief Boot USB update main process.
 *
 * @return Current process states.
 */
uint8_t boot_update_main(void)
{
    switch (boot_main_state)
    {
        case BOOT_IDLE:
            {
                if (usb_is_ok == true)
                {
                    boot_main_state = BOOT_REVE_WAIT;
                    usb_wait_cnt = BOOT_USB_WAIT_FOREVER;
                    usbd_ep_start_read(0, DAP_OUT_EP, (uint8_t *)&rece_message_packert, DAP_PACKET_SIZE);
                }    
            }
            break;
        case BOOT_SEND_PAGE_SIZE:
            {
                flash_unlock();
                boot_main_state = BOOT_SEND_WAIT;
                usb_wait_cnt = BOOT_USB_SEND_WAIT_TIME;
                send_message_packert.message_header.type = BOOT_CMD_SEND_PAGE_SIZE;
                send_message_packert.message_header.request.byte = 0;
                send_message_packert.message_header.value = CHIP_FLASH_PAGE_SIZE;
                send_message_packert.message_header.index = 0;
                send_message_packert.message_header.length = 0;
                usbd_ep_start_read(0, DAP_OUT_EP, (uint8_t *)&rece_message_packert, DAP_PACKET_SIZE);
                usbd_ep_start_write(0, DAP_IN_EP, (uint8_t *)&send_message_packert, sizeof(message_header_t));
            }
            break;
        case BOOT_SEND_REPLY:
            {
                boot_main_state = BOOT_SEND_WAIT;
                usb_wait_cnt = BOOT_USB_SEND_WAIT_TIME;
                usbd_ep_start_read(0, DAP_OUT_EP, (uint8_t *)&rece_message_packert, DAP_PACKET_SIZE);
                usbd_ep_start_write(0, DAP_IN_EP, (uint8_t *)&send_message_packert, sizeof(message_header_t));
            }
            break;
        case BOOT_WRITE_FLASH:
            {
                uint32_t page_addr = CHIP_APP_START +
                                     ((uint32_t)flash_write_info.page_cur_page * CHIP_FLASH_PAGE_SIZE);

                if ((page_addr < CHIP_APP_START) ||
                    ((page_addr + CHIP_FLASH_PAGE_SIZE) > (CONFIG_FLASH_START + CONFIG_FLASH_SIZE)))
                {
                    boot_main_state = BOOT_TIMEOUT;
                    break;
                }
                flash_erased = 1U;
                usb_wait_cnt = BOOT_FLASH_WRITE_WAIT_TIME;
                while (flash_erase_256byte(page_addr))
                {
                    usb_wait_cnt--;
                    if (usb_wait_cnt == 0)
                    {
                        boot_main_state = BOOT_TIMEOUT;
                        break;
                    }
                }
                if (boot_main_state == BOOT_TIMEOUT)
                    break;

                usb_wait_cnt = BOOT_FLASH_WRITE_WAIT_TIME;
                while (flash_program_256byte(page_addr,
                                             (uint32_t *)flash_write_info.page_cur_buffer))
                {
                    usb_wait_cnt--;
                    if (usb_wait_cnt == 0)
                    {
                        boot_main_state = BOOT_TIMEOUT;
                        break;
                    }
                }
                if ((boot_main_state == BOOT_TIMEOUT) ||
                    (flash_verify_256byte(page_addr,
                                          (uint32_t *)flash_write_info.page_cur_buffer) != 0U))
                {
                    boot_main_state = BOOT_TIMEOUT;
                    break;
                }

                boot_main_state = BOOT_SEND_WAIT;
                usb_wait_cnt = BOOT_USB_SEND_WAIT_TIME;
                usbd_ep_start_read(0, DAP_OUT_EP, (uint8_t *)&rece_message_packert, DAP_PACKET_SIZE);
                usbd_ep_start_write(0, DAP_IN_EP, (uint8_t *)&send_message_packert, sizeof(message_header_t));
            }
            break;
        case BOOT_CRC_VERIFICATION:
            {
                crc_cal_reset();
                boot_main_state = BOOT_SEND_WAIT;
                usb_wait_cnt = BOOT_USB_SEND_WAIT_TIME;
                send_message_packert.message_header.type = BOOT_CMD_CRC_SEND;
                send_message_packert.message_header.request.byte = 0;
                send_message_packert.message_header.value = 0;
                send_message_packert.message_header.index = 0;
                send_message_packert.message_header.length = 0;
                uint32_t crc_value = __UNALIGNED_UINT32_READ(rece_message_packert.message_data);
                if (crc_value != crc_cal_data((uint32_t *)CHIP_APP_START, (rece_message_packert.message_header.value * CHIP_FLASH_PAGE_SIZE) / 4))
                    send_message_packert.message_header.request.bits.crc_unmatched = 1;    
                usbd_ep_start_write(0, DAP_IN_EP, (uint8_t *)&send_message_packert, sizeof(message_header_t));
            }
            break;       
        case BOOT_SEND_WAIT:
        case BOOT_REVE_WAIT:
            {
                if (usb_wait_cnt != BOOT_USB_WAIT_FOREVER)         
                {
                    if (usb_wait_cnt > 0)
                        usb_wait_cnt--;
                    else
                        boot_main_state = BOOT_TIMEOUT;
                }
            }             
            break;
        case BOOT_TIMEOUT:
            usb_data_init();
            break;   
        case BOOT_END:
            flash_lock();
            break;    
        default:
            break;    
    }
    return boot_main_state;
}
