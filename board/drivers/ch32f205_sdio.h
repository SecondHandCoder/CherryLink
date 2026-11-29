#ifndef __CH32F205_SDIO_H__
#define __CH32F205_SDIO_H__

#include "ch32f20x.h"

// sdio error type
typedef enum
{
    /* special error */
    SD_CMD_CRC_FAIL = (1),     /*!< Command response received (but CRC check failed) */
    SD_DATA_CRC_FAIL = (2),    /*!< Data bock sent/received (CRC check Failed) */
    SD_CMD_RSP_TIMEOUT = (3),  /*!< Command response timeout */
    SD_DATA_TIMEOUT = (4),     /*!< Data time out */
    SD_TX_UNDERRUN = (5),      /*!< Transmit FIFO under-run */
    SD_RX_OVERRUN = (6),       /*!< Receive FIFO over-run */
    SD_START_BIT_ERR = (7),    /*!< Start bit not detected on all data signals in widE bus mode */
    SD_CMD_OUT_OF_RANGE = (8), /*!< CMD's argument was out of range.*/
    SD_ADDR_MISALIGNED = (9),  /*!< Misaligned address */
    SD_BLOCK_LEN_ERR = (10), /*!< Transferred block length is not allowed for the card or the number
                                of transferred bytes does not match the block length */
    SD_ERASE_SEQ_ERR = (11), /*!< An error in the sequence of erase command occurs.*/
    SD_BAD_ERASE_PARAM = (12),      /*!< An Invalid selection for erase groups */
    SD_WRITE_PROT_VIOLATION = (13), /*!< Attempt to program a write protect block */
    SD_LOCK_UNLOCK_FAILED = (14),   /*!< Sequence or password error has been detected in unlock
                                       command or if there was an attempt to access a locked card */
    SD_COM_CRC_FAILED = (15),       /*!< CRC check of the previous command failed */
    SD_ILLEGAL_CMD = (16),          /*!< Command is not legal for the card state */
    SD_CARD_ECC_FAILED = (17), /*!< Card internal ECC was applied but failed to correct the data */
    SD_CC_ERROR = (18),        /*!< Internal card controller error */
    SD_GENERAL_UNKNOWN_ERROR = (19), /*!< General or Unknown error */
    SD_STREAM_READ_UNDERRUN =
        (20), /*!< The card could not sustain data transfer in stream read operation. */
    SD_STREAM_WRITE_OVERRUN =
        (21),                    /*!< The card could not sustain data programming in stream mode */
    SD_CID_CSD_OVERWRITE = (22), /*!< CID/CSD overwrite error */
    SD_WP_ERASE_SKIP = (23),     /*!< only partial address space was erased */
    SD_CARD_ECC_DISABLED = (24), /*!< Command has been executed without using internal ECC */
    SD_ERASE_RESET = (25), /*!< Erase sequence was cleared before executing because an out of erase
                              sequence command was received */
    SD_AKE_SEQ_ERROR = (26), /*!< Error in sequence of authentication. */
    SD_INVALID_VOLTRANGE = (27),
    SD_ADDR_OUT_OF_RANGE = (28),
    SD_SWITCH_ERROR = (29),
    SD_SDIO_DISABLED = (30),
    SD_SDIO_FUNCTION_BUSY = (31),
    SD_SDIO_FUNCTION_FAILED = (32),
    SD_SDIO_UNKNOWN_FUNCTION = (33),
    /* Standard error */
    SD_INTERNAL_ERROR,
    SD_NOT_CONFIGURED,
    SD_REQUEST_PENDING,
    SD_REQUEST_NOT_APPLICABLE,
    SD_INVALID_PARAMETER,
    SD_UNSUPPORTED_FEATURE,
    SD_UNSUPPORTED_HW,
    SD_ERROR,
    SD_OK = 0
} SD_Error;

// sdio cmd instruction
#define SD_CMD_GO_IDLE_STATE        ((uint8_t) 0)
#define SD_CMD_SEND_OP_COND         ((uint8_t) 1)
#define SD_CMD_ALL_SEND_CID         ((uint8_t) 2)
#define SD_CMD_SET_REL_ADDR         ((uint8_t) 3)
#define SD_CMD_SET_DSR              ((uint8_t) 4)
#define SD_CMD_SDIO_SEN_OP_COND     ((uint8_t) 5)
#define SD_CMD_HS_SWITCH            ((uint8_t) 6)
#define SD_CMD_SEL_DESEL_CARD       ((uint8_t) 7)
#define SD_CMD_HS_SEND_EXT_CSD      ((uint8_t) 8)
#define SD_CMD_SEND_CSD             ((uint8_t) 9)
#define SD_CMD_SEND_CID             ((uint8_t) 10)
#define SD_CMD_READ_DAT_UNTIL_STOP  ((uint8_t) 11)
#define SD_CMD_STOP_TRANSMISSION    ((uint8_t) 12)
#define SD_CMD_SEND_STATUS          ((uint8_t) 13)
#define SD_CMD_HS_BUSTEST_READ      ((uint8_t) 14)
#define SD_CMD_GO_INACTIVE_STATE    ((uint8_t) 15)
#define SD_CMD_SET_BLOCKLEN         ((uint8_t) 16)
#define SD_CMD_READ_SINGLE_BLOCK    ((uint8_t) 17)
#define SD_CMD_READ_MULT_BLOCK      ((uint8_t) 18)
#define SD_CMD_HS_BUSTEST_WRITE     ((uint8_t) 19)
#define SD_CMD_WRITE_DAT_UNTIL_STOP ((uint8_t) 20)
#define SD_CMD_SET_BLOCK_COUNT      ((uint8_t) 23)
#define SD_CMD_WRITE_SINGLE_BLOCK   ((uint8_t) 24)
#define SD_CMD_WRITE_MULT_BLOCK     ((uint8_t) 25)
#define SD_CMD_PROG_CID             ((uint8_t) 26)
#define SD_CMD_PROG_CSD             ((uint8_t) 27)
#define SD_CMD_SET_WRITE_PROT       ((uint8_t) 28)
#define SD_CMD_CLR_WRITE_PROT       ((uint8_t) 29)
#define SD_CMD_SEND_WRITE_PROT      ((uint8_t) 30)
#define SD_CMD_SD_ERASE_GRP_START   ((uint8_t) 32)
#define SD_CMD_SD_ERASE_GRP_END     ((uint8_t) 33)
#define SD_CMD_ERASE_GRP_START      ((uint8_t) 35)
#define SD_CMD_ERASE_GRP_END        ((uint8_t) 36)
#define SD_CMD_ERASE                ((uint8_t) 38)
#define SD_CMD_FAST_IO              ((uint8_t) 39)
#define SD_CMD_GO_IRQ_STATE         ((uint8_t) 40)
#define SD_CMD_LOCK_UNLOCK          ((uint8_t) 42)
#define SD_CMD_APP_CMD              ((uint8_t) 55)
#define SD_CMD_APP_SD_SET_BUSWIDTH  ((uint8_t) 6)
#define SD_CMD_SD_APP_SEND_SCR      ((uint8_t) 51)
#define SD_CMD_APP_SD_SEND_OP_COND  ((uint8_t) 41)
#define SD_CMD_GEN_CMD              ((uint8_t) 56)
#define SD_CMD_NO_CMD               ((uint8_t) 64)

// sdio cmd parameter definition
#define SD_CHECK_PATTERN    ((uint32_t) 0x000001AA)
#define SD_WIDE_BUS_SUPPORT ((uint32_t) 0x00040000)
#define SD_ALLZERO          ((uint32_t) 0x00000000)

// sdio paramter
#define SDIO_CMD0TIMEOUT  ((uint32_t) 0x00010000)
#define SDIO_DATATIMEOUT  ((uint32_t) 0xFFFFFFFF)
#define SDIO_FIFO_ADDRESS ((uint32_t) 0x40018080)

/* Data transfer timeout in ms */
#define SDIO_TRANS_TIMEOUT_MS ((uint32_t) 3000)
#define SDIO_BLOCKSIZE        ((uint32_t) 512)

/* SD card info */
typedef struct
{
    uint32_t CardCapacity;  /* blocks count */
    uint16_t CardBlockSize; /* block size, usually 512 */
    uint8_t CardType;       /* SDSC / SDHC */
} SD_CardInfo;

// sd card OCR bits
#define SD_OCR_HCS                                          ((uint32_t) 0x40000000)
#define SD_OCR_CCS                                          ((uint32_t) 0x40000000)
#define SD_OCR_POWER_UP_BUSY                                ((uint32_t) 0x80000000)
#define SD_OCR_VOLTAGE_MASK                                 ((uint32_t) 0x00FF8000)

// sd card timeout (ms)
#define SDIO_INIT_TIMEOUT_MS                                ((uint32_t) 2000)
#define SDIO_CMD_TIMEOUT_MS                                 ((uint32_t) 100)


// sdio clk pin
#define PERIPHERAL_GPIO_SDIO_CLK_IDX                        GPIOC
#define PERIPHERAL_GPIO_SDIO_CLK_BIT                        (12)
#define PERIPHERAL_GPIO_SDIO_CLK_MASK                       GPIO_CFG_MASK_PIN_12
#define PERIPHERAL_GPIO_SDIO_CLK_APP_CFG                    GPIO_CFG_APP_PIN_12
#define PERIPHERAL_GPIO_SDIO_CLK_AIN_CFG                    GPIO_CFG_AIN_PIN_12
#define PERIPHERAL_GPIO_SDIO_CLK_RCC_EN()                   (RCC->APB2PCENR |= RCC_IOPCEN)

#if (PERIPHERAL_GPIO_SDIO_CLK_BIT < 8)
#define SDIO_CLK_TO_APP()                                   (PERIPHERAL_GPIO_SDIO_CLK_IDX->CFGLR = ((PERIPHERAL_GPIO_SDIO_CLK_IDX->CFGLR & PERIPHERAL_GPIO_SDIO_CLK_MASK) | PERIPHERAL_GPIO_SDIO_CLK_APP_CFG))
#define SDIO_CLK_TO_AIN()                                   (PERIPHERAL_GPIO_SDIO_CLK_IDX->CFGLR = ((PERIPHERAL_GPIO_SDIO_CLK_IDX->CFGLR & PERIPHERAL_GPIO_SDIO_CLK_MASK) | PERIPHERAL_GPIO_SDIO_CLK_AIN_CFG))
#else
#define SDIO_CLK_TO_APP()                                   (PERIPHERAL_GPIO_SDIO_CLK_IDX->CFGHR = ((PERIPHERAL_GPIO_SDIO_CLK_IDX->CFGHR & PERIPHERAL_GPIO_SDIO_CLK_MASK) | PERIPHERAL_GPIO_SDIO_CLK_APP_CFG))
#define SDIO_CLK_TO_AIN()                                   (PERIPHERAL_GPIO_SDIO_CLK_IDX->CFGHR = ((PERIPHERAL_GPIO_SDIO_CLK_IDX->CFGHR & PERIPHERAL_GPIO_SDIO_CLK_MASK) | PERIPHERAL_GPIO_SDIO_CLK_AIN_CFG))
#endif

// sdio d0 pin
#define PERIPHERAL_GPIO_SDIO_D0_IDX                         GPIOC
#define PERIPHERAL_GPIO_SDIO_D0_BIT                         (8)
#define PERIPHERAL_GPIO_SDIO_D0_MASK                        GPIO_CFG_MASK_PIN_8
#define PERIPHERAL_GPIO_SDIO_D0_APP_CFG                     GPIO_CFG_APP_PIN_8
#define PERIPHERAL_GPIO_SDIO_D0_AIN_CFG                     GPIO_CFG_AIN_PIN_8
#define PERIPHERAL_GPIO_SDIO_D0_RCC_EN()                    (RCC->APB2PCENR |= RCC_IOPCEN)

#if (PERIPHERAL_GPIO_SDIO_D0_BIT < 8)
#define SDIO_D0_TO_APP()                                   (PERIPHERAL_GPIO_SDIO_D0_IDX->CFGLR = ((PERIPHERAL_GPIO_SDIO_D0_IDX->CFGLR & PERIPHERAL_GPIO_SDIO_D0_MASK) | PERIPHERAL_GPIO_SDIO_D0_APP_CFG))
#define SDIO_D0_TO_AIN()                                   (PERIPHERAL_GPIO_SDIO_D0_IDX->CFGLR = ((PERIPHERAL_GPIO_SDIO_D0_IDX->CFGLR & PERIPHERAL_GPIO_SDIO_D0_MASK) | PERIPHERAL_GPIO_SDIO_D0_AIN_CFG))
#else
#define SDIO_D0_TO_APP()                                   (PERIPHERAL_GPIO_SDIO_D0_IDX->CFGHR = ((PERIPHERAL_GPIO_SDIO_D0_IDX->CFGHR & PERIPHERAL_GPIO_SDIO_D0_MASK) | PERIPHERAL_GPIO_SDIO_D0_APP_CFG))
#define SDIO_D0_TO_AIN()                                   (PERIPHERAL_GPIO_SDIO_D0_IDX->CFGHR = ((PERIPHERAL_GPIO_SDIO_D0_IDX->CFGHR & PERIPHERAL_GPIO_SDIO_D0_MASK) | PERIPHERAL_GPIO_SDIO_D0_AIN_CFG))
#endif

// sdio d1 pin
#define PERIPHERAL_GPIO_SDIO_D1_IDX                         GPIOC
#define PERIPHERAL_GPIO_SDIO_D1_BIT                         (9)
#define PERIPHERAL_GPIO_SDIO_D1_MASK                        GPIO_CFG_MASK_PIN_9
#define PERIPHERAL_GPIO_SDIO_D1_APP_CFG                     GPIO_CFG_APP_PIN_9
#define PERIPHERAL_GPIO_SDIO_D1_AIN_CFG                     GPIO_CFG_AIN_PIN_9
#define PERIPHERAL_GPIO_SDIO_D1_RCC_EN()                    (RCC->APB2PCENR |= RCC_IOPCEN)

#if (PERIPHERAL_GPIO_SDIO_D1_BIT < 8)
#define SDIO_D1_TO_APP()                                   (PERIPHERAL_GPIO_SDIO_D1_IDX->CFGLR = ((PERIPHERAL_GPIO_SDIO_D1_IDX->CFGLR & PERIPHERAL_GPIO_SDIO_D1_MASK) | PERIPHERAL_GPIO_SDIO_D1_APP_CFG))
#define SDIO_D1_TO_AIN()                                   (PERIPHERAL_GPIO_SDIO_D1_IDX->CFGLR = ((PERIPHERAL_GPIO_SDIO_D1_IDX->CFGLR & PERIPHERAL_GPIO_SDIO_D1_MASK) | PERIPHERAL_GPIO_SDIO_D1_AIN_CFG))
#else
#define SDIO_D1_TO_APP()                                   (PERIPHERAL_GPIO_SDIO_D1_IDX->CFGHR = ((PERIPHERAL_GPIO_SDIO_D1_IDX->CFGHR & PERIPHERAL_GPIO_SDIO_D1_MASK) | PERIPHERAL_GPIO_SDIO_D1_APP_CFG))
#define SDIO_D1_TO_AIN()                                   (PERIPHERAL_GPIO_SDIO_D1_IDX->CFGHR = ((PERIPHERAL_GPIO_SDIO_D1_IDX->CFGHR & PERIPHERAL_GPIO_SDIO_D1_MASK) | PERIPHERAL_GPIO_SDIO_D1_AIN_CFG))
#endif

// sdio d2 pin
#define PERIPHERAL_GPIO_SDIO_D2_IDX                         GPIOC
#define PERIPHERAL_GPIO_SDIO_D2_BIT                         (10)
#define PERIPHERAL_GPIO_SDIO_D2_MASK                        GPIO_CFG_MASK_PIN_10
#define PERIPHERAL_GPIO_SDIO_D2_APP_CFG                     GPIO_CFG_APP_PIN_10
#define PERIPHERAL_GPIO_SDIO_D2_AIN_CFG                     GPIO_CFG_AIN_PIN_10
#define PERIPHERAL_GPIO_SDIO_D2_RCC_EN()                    (RCC->APB2PCENR |= RCC_IOPCEN)

#if (PERIPHERAL_GPIO_SDIO_D2_BIT < 8)
#define SDIO_D2_TO_APP()                                   (PERIPHERAL_GPIO_SDIO_D2_IDX->CFGLR = ((PERIPHERAL_GPIO_SDIO_D2_IDX->CFGLR & PERIPHERAL_GPIO_SDIO_D2_MASK) | PERIPHERAL_GPIO_SDIO_D2_APP_CFG))
#define SDIO_D2_TO_AIN()                                   (PERIPHERAL_GPIO_SDIO_D2_IDX->CFGLR = ((PERIPHERAL_GPIO_SDIO_D2_IDX->CFGLR & PERIPHERAL_GPIO_SDIO_D2_MASK) | PERIPHERAL_GPIO_SDIO_D2_AIN_CFG))
#else
#define SDIO_D2_TO_APP()                                   (PERIPHERAL_GPIO_SDIO_D2_IDX->CFGHR = ((PERIPHERAL_GPIO_SDIO_D2_IDX->CFGHR & PERIPHERAL_GPIO_SDIO_D2_MASK) | PERIPHERAL_GPIO_SDIO_D2_APP_CFG))
#define SDIO_D2_TO_AIN()                                   (PERIPHERAL_GPIO_SDIO_D2_IDX->CFGHR = ((PERIPHERAL_GPIO_SDIO_D2_IDX->CFGHR & PERIPHERAL_GPIO_SDIO_D2_MASK) | PERIPHERAL_GPIO_SDIO_D2_AIN_CFG))
#endif

// sdio d3 pin
#define PERIPHERAL_GPIO_SDIO_D3_IDX                         GPIOC
#define PERIPHERAL_GPIO_SDIO_D3_BIT                         (11)
#define PERIPHERAL_GPIO_SDIO_D3_MASK                        GPIO_CFG_MASK_PIN_11
#define PERIPHERAL_GPIO_SDIO_D3_APP_CFG                     GPIO_CFG_APP_PIN_11
#define PERIPHERAL_GPIO_SDIO_D3_AIN_CFG                     GPIO_CFG_AIN_PIN_11
#define PERIPHERAL_GPIO_SDIO_D3_RCC_EN()                    (RCC->APB2PCENR |= RCC_IOPCEN)

#if (PERIPHERAL_GPIO_SDIO_D3_BIT < 8)
#define SDIO_D3_TO_APP()                                   (PERIPHERAL_GPIO_SDIO_D3_IDX->CFGLR = ((PERIPHERAL_GPIO_SDIO_D3_IDX->CFGLR & PERIPHERAL_GPIO_SDIO_D3_MASK) | PERIPHERAL_GPIO_SDIO_D3_APP_CFG))
#define SDIO_D3_TO_AIN()                                   (PERIPHERAL_GPIO_SDIO_D3_IDX->CFGLR = ((PERIPHERAL_GPIO_SDIO_D3_IDX->CFGLR & PERIPHERAL_GPIO_SDIO_D3_MASK) | PERIPHERAL_GPIO_SDIO_D3_AIN_CFG))
#else
#define SDIO_D3_TO_APP()                                   (PERIPHERAL_GPIO_SDIO_D3_IDX->CFGHR = ((PERIPHERAL_GPIO_SDIO_D3_IDX->CFGHR & PERIPHERAL_GPIO_SDIO_D3_MASK) | PERIPHERAL_GPIO_SDIO_D3_APP_CFG))
#define SDIO_D3_TO_AIN()                                   (PERIPHERAL_GPIO_SDIO_D3_IDX->CFGHR = ((PERIPHERAL_GPIO_SDIO_D3_IDX->CFGHR & PERIPHERAL_GPIO_SDIO_D3_MASK) | PERIPHERAL_GPIO_SDIO_D3_AIN_CFG))
#endif

// sdio cmd pin
#define PERIPHERAL_GPIO_SDIO_CMD_IDX                        GPIOD
#define PERIPHERAL_GPIO_SDIO_CMD_BIT                        (2)
#define PERIPHERAL_GPIO_SDIO_CMD_MASK                       GPIO_CFG_MASK_PIN_2
#define PERIPHERAL_GPIO_SDIO_CMD_APP_CFG                    GPIO_CFG_APP_PIN_2
#define PERIPHERAL_GPIO_SDIO_CMD_AIN_CFG                    GPIO_CFG_AIN_PIN_2
#define PERIPHERAL_GPIO_SDIO_CMD_RCC_EN()                   (RCC->APB2PCENR |= RCC_IOPDEN)

#if (PERIPHERAL_GPIO_SDIO_CMD_BIT < 8)
#define SDIO_CMD_TO_APP()                                   (PERIPHERAL_GPIO_SDIO_CMD_IDX->CFGLR = ((PERIPHERAL_GPIO_SDIO_CMD_IDX->CFGLR & PERIPHERAL_GPIO_SDIO_CMD_MASK) | PERIPHERAL_GPIO_SDIO_CMD_APP_CFG))
#define SDIO_CMD_TO_AIN()                                   (PERIPHERAL_GPIO_SDIO_CMD_IDX->CFGLR = ((PERIPHERAL_GPIO_SDIO_CMD_IDX->CFGLR & PERIPHERAL_GPIO_SDIO_CMD_MASK) | PERIPHERAL_GPIO_SDIO_CMD_AIN_CFG))
#else
#define SDIO_CMD_TO_APP()                                   (PERIPHERAL_GPIO_SDIO_CMD_IDX->CFGHR = ((PERIPHERAL_GPIO_SDIO_CMD_IDX->CFGHR & PERIPHERAL_GPIO_SDIO_CMD_MASK) | PERIPHERAL_GPIO_SDIO_CMD_APP_CFG))
#define SDIO_CMD_TO_AIN()                                   (PERIPHERAL_GPIO_SDIO_CMD_IDX->CFGHR = ((PERIPHERAL_GPIO_SDIO_CMD_IDX->CFGHR & PERIPHERAL_GPIO_SDIO_CMD_MASK) | PERIPHERAL_GPIO_SDIO_CMD_AIN_CFG))
#endif

// sdio cd pin
#define PERIPHERAL_GPIO_SDIO_CD_IDX                         GPIOA
#define PERIPHERAL_GPIO_SDIO_CD_BIT                         (11)
#define PERIPHERAL_GPIO_SDIO_CD_MASK                        GPIO_CFG_MASK_PIN_11
#define PERIPHERAL_GPIO_SDIO_CD_FIN_CFG                     GPIO_CFG_FIN_PIN_11
#define PERIPHERAL_GPIO_SDIO_CD_RCC_EN()                    (RCC->APB2PCENR |= RCC_IOPAEN)

#if (PERIPHERAL_GPIO_SDIO_CD_BIT < 8)
#define SDIO_CD_TO_FIN()                                   (PERIPHERAL_GPIO_SDIO_CD_IDX->CFGLR = ((PERIPHERAL_GPIO_SDIO_CD_IDX->CFGLR & PERIPHERAL_GPIO_SDIO_CD_MASK) | PERIPHERAL_GPIO_SDIO_CD_FIN_CFG))
#else
#define SDIO_CD_TO_FIN()                                   (PERIPHERAL_GPIO_SDIO_CD_IDX->CFGHR = ((PERIPHERAL_GPIO_SDIO_CD_IDX->CFGHR & PERIPHERAL_GPIO_SDIO_CD_MASK) | PERIPHERAL_GPIO_SDIO_CD_FIN_CFG))
#endif

// sdio config
#define SDIO_IRQ_VECTOR                                     SDIO_IRQn
#define SDIO_IRQ_HANDLE                                     SDIO_IRQHandler
#define SDIO_RCC_EN()                                       (RCC->AHBPCENR |= RCC_SDIO)

// sdio dma config
#define SDIO_DMA_RCC_EN()                                   (RCC->AHBPCENR |= RCC_DMA2EN)
#define SDIO_DMA_CHANNEL                                    DMA2_Channel4
#define SDIO_DMA_IRQ_VECTOR                                 DMA2_Channel4_IRQn
#define SDIO_DMA_IRQ_HANDLE                                 DMA2_Channel4_IRQHandler

/* DBLOCKSIZE = 9 => 2^9 = 512 bytes per block */
#define SDIO_BLOCK_SIZE_VALUE                               ((uint32_t) 0x09)

/* Low-level register API (ch32f205_sdio.c) */
void sdio_send_cmd(uint8_t cmdindex, uint32_t waitresp, uint32_t arg);
SD_Error sdio_cmd_sent_wait(uint32_t timeout_ms);
SD_Error sdio_cmd_resp_wait(uint32_t timeout_ms);
SD_Error sdio_send_app_cmd(uint32_t rca, uint8_t cmdindex, uint32_t arg, uint32_t timeout_ms);
void sdio_gpio_init(void);
void sdio_gpio_deinit(void);
void sdio_trans_init(void);
void sdio_param_init(void);
void sdio_param_deinit(void);
void sdio_set_clock(uint32_t freq_hz);
uint8_t sdio_is_card_ready(void);
void sdio_set_card_ready(uint8_t ready);

#endif
