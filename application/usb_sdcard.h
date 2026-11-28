#ifndef __USB_SDCARD_H__
#define __USB_SDCARD_H__

#include "ch32f20x.h"
#include "ch32f205_sdio.h"

/* Card-detect pin macros */
#define PERIPHERAL_GPIO_SDIO_CD_IDX        GPIOA
#define PERIPHERAL_GPIO_SDIO_CD_BIT        (11)
#define PERIPHERAL_GPIO_SDIO_CD_MASK       GPIO_CFG_MASK_PIN_11
#define PERIPHERAL_GPIO_SDIO_CD_PIN_CFG    GPIO_CFG_PIN_PIN_11
#define PERIPHERAL_GPIO_SDIO_CD_UP_CFG     GPIO_BSHR_BS11
#define PERIPHERAL_GPIO_SDIO_CD_RCC_EN()   (RCC->APB2PCENR |= RCC_IOPAEN)
#define PERIPHERAL_GPIO_SDIO_AFIO_RCC_EN() (RCC->APB2PCENR |= RCC_AFIOEN)

#if (PERIPHERAL_GPIO_SDIO_CD_BIT < 8)
#define SDIO_CD_TO_PIN()                                                                           \
    (PERIPHERAL_GPIO_SDIO_CD_IDX->CFGLR =                                                          \
         ((PERIPHERAL_GPIO_SDIO_CD_IDX->CFGLR & PERIPHERAL_GPIO_SDIO_CD_MASK) |                    \
          PERIPHERAL_GPIO_SDIO_CD_PIN_CFG))
#else
#define SDIO_CD_TO_PIN()                                                                           \
    (PERIPHERAL_GPIO_SDIO_CD_IDX->CFGHR =                                                          \
         ((PERIPHERAL_GPIO_SDIO_CD_IDX->CFGHR & PERIPHERAL_GPIO_SDIO_CD_MASK) |                    \
          PERIPHERAL_GPIO_SDIO_CD_PIN_CFG))
#endif

#define SDIO_CD_TO_UP() (PERIPHERAL_GPIO_SDIO_CD_IDX->BSHR = PERIPHERAL_GPIO_SDIO_CD_UP_CFG)

/* Global card info */
extern SD_CardInfo g_sd_cardinfo;

/* High-level SDIO workflow API (usb_sdcard.c) */
void sdio_init(void);
void sdio_deinit(void);
void sdio_get_card_info(void);
SD_Error sdio_read_blocks(uint8_t *buf, uint32_t start_block, uint32_t nblocks);
SD_Error sdio_write_blocks(uint8_t *buf, uint32_t start_block, uint32_t nblocks);

/* Card-detect / hotplug */
void usb_sdcard_cd_pin_exit_config(void);
void usb_sdcard_cd_pin_config(void);
void usb_sdcard_preinit(void);
void usb_sdcard_init(void);

#endif
