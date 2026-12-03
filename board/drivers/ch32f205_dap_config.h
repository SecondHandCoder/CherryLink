#ifndef __CH32F205_DAP_CONFIG_H__
#define __CH32F205_DAP_CONFIG_H__

#include "usb_config.h"
#include "ch32f20x.h"

/// Indicate that Serial Wire Debug (SWD) communication mode is available at the Debug Access Port.
/// This information is returned by the command \ref DAP_Info as part of <b>Capabilities</b>.
#define DAP_SWD 1U ///< SWD Mode:  1 = available, 0 = not available.

/// Indicate that JTAG communication mode is available at the Debug Port.
/// This information is returned by the command \ref DAP_Info as part of <b>Capabilities</b>.
#define DAP_JTAG 1U ///< JTAG Mode: 1 = available, 0 = not available.

/// Configure maximum number of JTAG devices on the scan chain connected to the Debug Access Port.
/// This setting impacts the RAM requirements of the Debug Unit. Valid range is 1 .. 255.
#define DAP_JTAG_DEV_CNT 4U ///< Maximum number of JTAG devices on scan chain.

/// Default communication mode on the Debug Access Port.
/// Used for the command \ref DAP_Connect when Port Default mode is selected.
#define DAP_DEFAULT_PORT 1U ///< Default JTAG/SWJ Port Mode: 1 = SWD, 2 = JTAG.

/// Default communication speed on the Debug Access Port for SWD and JTAG mode.
/// Used to initialize the default SWD/JTAG clock frequency.
/// The command \ref DAP_SWJ_Clock can be used to overwrite this default setting.
#define DAP_DEFAULT_SWJ_CLOCK 4500000U ///< Default SWD/JTAG clock frequency in Hz.

/// Maximum Package Size for Command and Response data.
/// This configuration settings is used to optimize the communication performance with the
/// debugger and depends on the USB peripheral. Typical vales are 64 for Full-speed USB HID or
/// WinUSB, 1024 for High-speed USB HID and 512 for High-speed USB WinUSB.
#ifdef CONFIG_USB_HS
#define DAP_PACKET_SIZE 512U ///< Specifies Packet Size in bytes.
#else
#define DAP_PACKET_SIZE 64U  ///< Specifies Packet Size in bytes (FS mode).
#endif
#define DAP_HID_PACKET_SIZE 64U ///< CMSIS-DAP v1 HID fixed 64-byte report size.

/// Maximum Package Buffers for Command and Response data.
/// This configuration settings is used to optimize the communication performance with the
/// debugger and depends on the USB peripheral. For devices with limited RAM or USB buffer the
/// setting can be reduced (valid range is 1 .. 255).
#define DAP_PACKET_COUNT 2U ///< Specifies number of packets buffered.

/// Clock frequency of the Test Domain Timer. Timer value is returned with \ref TIMESTAMP_GET.
#define TIMESTAMP_CLOCK 144000000U ///< Timestamp clock in Hz (0 = timestamps not supported).

/// Indicate that UART Communication Port is available.
/// This information is returned by the command \ref DAP_Info as part of <b>Capabilities</b>.
#ifdef __BUILD_BOOT__
#define DAP_UART  0U ///< DAP UART:  1 = available, 0 = not available.
#define DAP_UDISK 0U ///< DAP UDISK: 1 = available, 0 = not available.
#define DAP_PROG  0U ///< DAP PROG:  1 = available, 0 = not available.
#define DAP_HID   0U ///< DAP HID:   1 = available, 0 = not available.
#else
#define DAP_UART  1U ///< DAP UART:  1 = available, 0 = not available.
#define DAP_UDISK 1U ///< DAP UDISK: 1 = available, 0 = not available.
#define DAP_PROG  1U ///< DAP PROG:  1 = available, 0 = not available.
#define DAP_HID   1U ///< DAP HID:   1 = available, 0 = not available.
#endif

// LED
#define PERIPHERAL_LED_CON_IDX                              GPIOC
#define PERIPHERAL_LED_CON_PIN                              GPIO_BSHR_BS7
#define PERIPHERAL_LED_CON_BIT                              (7)
#define PERIPHERAL_LED_CON_MASK                             GPIO_CFG_MASK_PIN_7
#define PERIPHERAL_LED_CON_OPP_CFG                          GPIO_CFG_OPP_PIN_7
#define PERIPHERAL_LED_CON_RCC_EN()                         (RCC->APB2PCENR |= RCC_IOPCEN)

#if (PERIPHERAL_LED_CON_BIT < 8)    
#define DAP_LED_CON_TO_OPP()                                (PERIPHERAL_LED_CON_IDX->CFGLR = ((PERIPHERAL_LED_CON_IDX->CFGLR & PERIPHERAL_LED_CON_MASK) | PERIPHERAL_LED_CON_OPP_CFG))
#else
#define DAP_LED_CON_TO_OPP()                                (PERIPHERAL_LED_CON_IDX->CFGHR = ((PERIPHERAL_LED_CON_IDX->CFGHR & PERIPHERAL_LED_CON_MASK) | PERIPHERAL_LED_CON_OPP_CFG))
#endif

#define DAP_LED_CON_SET_ON()                                (PERIPHERAL_LED_CON_IDX->BCR = PERIPHERAL_LED_CON_PIN)  
#define DAP_LED_CON_SET_OFF()                               (PERIPHERAL_LED_CON_IDX->BSHR = PERIPHERAL_LED_CON_PIN)


#define PERIPHERAL_LED_STA_IDX                              GPIOC
#define PERIPHERAL_LED_STA_PIN                              GPIO_BSHR_BS6
#define PERIPHERAL_LED_STA_BIT                              (6)
#define PERIPHERAL_LED_STA_MASK                             GPIO_CFG_MASK_PIN_6
#define PERIPHERAL_LED_STA_OPP_CFG                          GPIO_CFG_OPP_PIN_6
#define PERIPHERAL_LED_STA_RCC_EN()                         (RCC->APB2PCENR |= RCC_IOPCEN)

#if (PERIPHERAL_LED_STA_BIT < 8)    
#define DAP_LED_STA_TO_OPP()                                (PERIPHERAL_LED_STA_IDX->CFGLR = ((PERIPHERAL_LED_STA_IDX->CFGLR & PERIPHERAL_LED_STA_MASK) | PERIPHERAL_LED_STA_OPP_CFG))
#else
#define DAP_LED_STA_TO_OPP()                                (PERIPHERAL_LED_STA_IDX->CFGHR = ((PERIPHERAL_LED_STA_IDX->CFGHR & PERIPHERAL_LED_STA_MASK) | PERIPHERAL_LED_STA_OPP_CFG))
#endif

#define DAP_LED_STA_SET_ON()                                (PERIPHERAL_LED_STA_IDX->BCR = PERIPHERAL_LED_STA_PIN)
#define DAP_LED_STA_SET_OFF()                               (PERIPHERAL_LED_STA_IDX->BSHR = PERIPHERAL_LED_STA_PIN)


// CTRL
// CTRL0 - TCK
#define PERIPHERAL_CTRL0_IDX                                GPIOA
#define PERIPHERAL_CTRL0_PIN                                GPIO_BSHR_BS4
#define PERIPHERAL_CTRL0_BIT                                (4)
#define PERIPHERAL_CTRL0_MASK                               GPIO_CFG_MASK_PIN_4
#define PERIPHERAL_CTRL0_OPP_CFG                            GPIO_CFG_OPP_PIN_4
#define PERIPHERAL_CTRL0_RCC_EN()                           (RCC->APB2PCENR |= RCC_IOPAEN)

#if (PERIPHERAL_CTRL0_BIT < 8)    
#define CTRL0_TO_OPP()                                      (PERIPHERAL_CTRL0_IDX->CFGLR = ((PERIPHERAL_CTRL0_IDX->CFGLR & PERIPHERAL_CTRL0_MASK) | PERIPHERAL_CTRL0_OPP_CFG))
#else
#define CTRL0_TO_OPP()                                      (PERIPHERAL_CTRL0_IDX->CFGHR = ((PERIPHERAL_CTRL0_IDX->CFGHR & PERIPHERAL_CTRL0_MASK) | PERIPHERAL_CTRL0_OPP_CFG))
#endif

#define DAP_TCK_TO_OUT()                                    (PERIPHERAL_CTRL0_IDX->BSHR = PERIPHERAL_CTRL0_PIN)
#define DAP_TCK_TO_IN()                                     (PERIPHERAL_CTRL0_IDX->BCR = PERIPHERAL_CTRL0_PIN)     

// CTRL1 - TMS-MO
#define PERIPHERAL_CTRL1_IDX                                GPIOC
#define PERIPHERAL_CTRL1_PIN                                GPIO_BSHR_BS3
#define PERIPHERAL_CTRL1_BIT                                (3)
#define PERIPHERAL_CTRL1_MASK                               GPIO_CFG_MASK_PIN_3
#define PERIPHERAL_CTRL1_OPP_CFG                            GPIO_CFG_OPP_PIN_3
#define PERIPHERAL_CTRL1_RCC_EN()                           (RCC->APB2PCENR |= RCC_IOPCEN)

#if (PERIPHERAL_CTRL1_BIT < 8)    
#define CTRL1_TO_OPP()                                      (PERIPHERAL_CTRL1_IDX->CFGLR = ((PERIPHERAL_CTRL1_IDX->CFGLR & PERIPHERAL_CTRL1_MASK) | PERIPHERAL_CTRL1_OPP_CFG))
#else
#define CTRL1_TO_OPP()                                      (PERIPHERAL_CTRL1_IDX->CFGHR = ((PERIPHERAL_CTRL1_IDX->CFGHR & PERIPHERAL_CTRL1_MASK) | PERIPHERAL_CTRL1_OPP_CFG))
#endif

#define DAP_SWD_TMS_TO_OUT()                                (PERIPHERAL_CTRL1_IDX->BSHR = PERIPHERAL_CTRL1_PIN)
#define DAP_SWD_TMS_TO_IN()                                 (PERIPHERAL_CTRL1_IDX->BCR = PERIPHERAL_CTRL1_PIN)
#define DAP_JTAG_TMS_TO_OUT()                               DAP_SWD_TMS_TO_OUT()          
#define DAP_JTAG_TMS_TO_IN()                                DAP_SWD_TMS_TO_IN()

// CTRL2 - TDI
#define PERIPHERAL_CTRL2_IDX                                GPIOA
#define PERIPHERAL_CTRL2_PIN                                GPIO_BSHR_BS1
#define PERIPHERAL_CTRL2_BIT                                (1)
#define PERIPHERAL_CTRL2_MASK                               GPIO_CFG_MASK_PIN_1
#define PERIPHERAL_CTRL2_OPP_CFG                            GPIO_CFG_OPP_PIN_1
#define PERIPHERAL_CTRL2_RCC_EN()                           (RCC->APB2PCENR |= RCC_IOPAEN)

#if (PERIPHERAL_CTRL2_BIT < 8)    
#define CTRL2_TO_OPP()                                      (PERIPHERAL_CTRL2_IDX->CFGLR = ((PERIPHERAL_CTRL2_IDX->CFGLR & PERIPHERAL_CTRL2_MASK) | PERIPHERAL_CTRL2_OPP_CFG))
#else
#define CTRL2_TO_OPP()                                      (PERIPHERAL_CTRL2_IDX->CFGHR = ((PERIPHERAL_CTRL2_IDX->CFGHR & PERIPHERAL_CTRL2_MASK) | PERIPHERAL_CTRL2_OPP_CFG))
#endif

#define DAP_JTAG_TDI_TO_OUT()                               (PERIPHERAL_CTRL2_IDX->BSHR = PERIPHERAL_CTRL2_PIN)          
#define DAP_JTAG_TDI_TO_IN()                                (PERIPHERAL_CTRL2_IDX->BCR = PERIPHERAL_CTRL2_PIN)

// CTRL3 - TX
#define PERIPHERAL_CTRL3_IDX                                GPIOC
#define PERIPHERAL_CTRL3_PIN                                GPIO_BSHR_BS1
#define PERIPHERAL_CTRL3_BIT                                (1)
#define PERIPHERAL_CTRL3_MASK                               GPIO_CFG_MASK_PIN_1
#define PERIPHERAL_CTRL3_OPP_CFG                            GPIO_CFG_OPP_PIN_1
#define PERIPHERAL_CTRL3_RCC_EN()                           (RCC->APB2PCENR |= RCC_IOPCEN)
 
#if (PERIPHERAL_CTRL3_BIT < 8)    
#define CTRL3_TO_OPP()                                      (PERIPHERAL_CTRL3_IDX->CFGLR = ((PERIPHERAL_CTRL3_IDX->CFGLR & PERIPHERAL_CTRL3_MASK) | PERIPHERAL_CTRL3_OPP_CFG))
#else
#define CTRL3_TO_OPP()                                      (PERIPHERAL_CTRL3_IDX->CFGHR = ((PERIPHERAL_CTRL3_IDX->CFGHR & PERIPHERAL_CTRL3_MASK) | PERIPHERAL_CTRL3_OPP_CFG))
#endif

#define DAP_USB_CDC_TO_OUT()                                (PERIPHERAL_CTRL3_IDX->BSHR = PERIPHERAL_CTRL3_PIN)
#define DAP_USB_CDC_TO_IN()                                 (PERIPHERAL_CTRL3_IDX->BCR = PERIPHERAL_CTRL3_PIN)


// SWD
#define PERIPHERAL_GPIO_TCK_SWD_IDX                         GPIOA
#define PERIPHERAL_GPIO_TCK_SWD_PIN                         GPIO_BSHR_BS5
#define PERIPHERAL_GPIO_TCK_SWD_BIT                         (5)
#define PERIPHERAL_GPIO_TCK_SWD_MASK                        GPIO_CFG_MASK_PIN_5
#define PERIPHERAL_GPIO_TCK_SWD_OPP_CFG                     GPIO_CFG_OPP_PIN_5
#define PERIPHERAL_GPIO_TCK_SWD_APP_CFG                     GPIO_CFG_APP_PIN_5
#define PERIPHERAL_GPIO_TCK_SWD_AIN_CFG                     GPIO_CFG_AIN_PIN_5
#define PERIPHERAL_GPIO_TCK_SWD_RCC_EN()                    (RCC->APB2PCENR |= RCC_IOPAEN)

#define PERIPHERAL_GPIO_TMS_MO_IDX                          GPIOA
#define PERIPHERAL_GPIO_TMS_MO_PIN                          GPIO_BSHR_BS7
#define PERIPHERAL_GPIO_TMS_MO_BIT                          (7)
#define PERIPHERAL_GPIO_TMS_MO_MASK                         GPIO_CFG_MASK_PIN_7
#define PERIPHERAL_GPIO_TMS_MO_OPP_CFG                      GPIO_CFG_OPP_PIN_7
#define PERIPHERAL_GPIO_TMS_MO_APP_CFG                      GPIO_CFG_APP_PIN_7
#define PERIPHERAL_GPIO_TMS_MO_AIN_CFG                      GPIO_CFG_AIN_PIN_7
#define PERIPHERAL_GPIO_TMS_MO_RCC_EN()                     (RCC->APB2PCENR |= RCC_IOPAEN)

#define PERIPHERAL_GPIO_TMS_MI_IDX                          GPIOA
#define PERIPHERAL_GPIO_TMS_MI_PIN                          GPIO_BSHR_BS6
#define PERIPHERAL_GPIO_TMS_MI_BIT                          (6)
#define PERIPHERAL_GPIO_TMS_MI_MASK                         GPIO_CFG_MASK_PIN_6
#define PERIPHERAL_GPIO_TMS_MI_FIN_CFG                      GPIO_CFG_FIN_PIN_6
#define PERIPHERAL_GPIO_TMS_MI_AIN_CFG                      GPIO_CFG_AIN_PIN_6
#define PERIPHERAL_GPIO_TMS_MI_RCC_EN()                     (RCC->APB2PCENR |= RCC_IOPAEN)

#if (PERIPHERAL_GPIO_TCK_SWD_BIT < 8)
#define DAP_SWD_TCK_TO_OPP()                                (PERIPHERAL_GPIO_TCK_SWD_IDX->CFGLR = ((PERIPHERAL_GPIO_TCK_SWD_IDX->CFGLR & PERIPHERAL_GPIO_TCK_SWD_MASK) | PERIPHERAL_GPIO_TCK_SWD_OPP_CFG))
#define DAP_SWD_TCK_TO_APP()                                (PERIPHERAL_GPIO_TCK_SWD_IDX->CFGLR = ((PERIPHERAL_GPIO_TCK_SWD_IDX->CFGLR & PERIPHERAL_GPIO_TCK_SWD_MASK) | PERIPHERAL_GPIO_TCK_SWD_APP_CFG))
#define DAP_SWD_TCK_TO_AIN()                                (PERIPHERAL_GPIO_TCK_SWD_IDX->CFGLR = ((PERIPHERAL_GPIO_TCK_SWD_IDX->CFGLR & PERIPHERAL_GPIO_TCK_SWD_MASK) | PERIPHERAL_GPIO_TCK_SWD_AIN_CFG))
#else
#define DAP_SWD_TCK_TO_OPP()                                (PERIPHERAL_GPIO_TCK_SWD_IDX->CFGHR = ((PERIPHERAL_GPIO_TCK_SWD_IDX->CFGHR & PERIPHERAL_GPIO_TCK_SWD_MASK) | PERIPHERAL_GPIO_TCK_SWD_OPP_CFG))
#define DAP_SWD_TCK_TO_APP()                                (PERIPHERAL_GPIO_TCK_SWD_IDX->CFGHR = ((PERIPHERAL_GPIO_TCK_SWD_IDX->CFGHR & PERIPHERAL_GPIO_TCK_SWD_MASK) | PERIPHERAL_GPIO_TCK_SWD_APP_CFG))
#define DAP_SWD_TCK_TO_AIN()                                (PERIPHERAL_GPIO_TCK_SWD_IDX->CFGHR = ((PERIPHERAL_GPIO_TCK_SWD_IDX->CFGHR & PERIPHERAL_GPIO_TCK_SWD_MASK) | PERIPHERAL_GPIO_TCK_SWD_AIN_CFG))
#endif
#define DAP_SWD_TCK_TO_HIGH()                               (PERIPHERAL_GPIO_TCK_SWD_IDX->BSHR = PERIPHERAL_GPIO_TCK_SWD_PIN)
#define DAP_SWD_TCK_TO_LOW()                                (PERIPHERAL_GPIO_TCK_SWD_IDX->BCR = PERIPHERAL_GPIO_TCK_SWD_PIN)
#define DAP_SWD_TCK_GET()                                   ((PERIPHERAL_GPIO_TCK_SWD_IDX->OUTDR & PERIPHERAL_GPIO_TCK_SWD_PIN) >> PERIPHERAL_GPIO_TCK_SWD_BIT)

#if (PERIPHERAL_GPIO_TMS_MO_BIT < 8)
#define DAP_SWD_TMS_MO_TO_OPP()                             (PERIPHERAL_GPIO_TMS_MO_IDX->CFGLR = ((PERIPHERAL_GPIO_TMS_MO_IDX->CFGLR & PERIPHERAL_GPIO_TMS_MO_MASK) | PERIPHERAL_GPIO_TMS_MO_OPP_CFG))
#define DAP_SWD_TMS_MO_TO_APP()                             (PERIPHERAL_GPIO_TMS_MO_IDX->CFGLR = ((PERIPHERAL_GPIO_TMS_MO_IDX->CFGLR & PERIPHERAL_GPIO_TMS_MO_MASK) | PERIPHERAL_GPIO_TMS_MO_APP_CFG))
#define DAP_SWD_TMS_MO_TO_AIN()                             (PERIPHERAL_GPIO_TMS_MO_IDX->CFGLR = ((PERIPHERAL_GPIO_TMS_MO_IDX->CFGLR & PERIPHERAL_GPIO_TMS_MO_MASK) | PERIPHERAL_GPIO_TMS_MO_AIN_CFG))
#define DAP_SWD_TMS_MI_TO_FIN()                             (PERIPHERAL_GPIO_TMS_MI_IDX->CFGLR = ((PERIPHERAL_GPIO_TMS_MI_IDX->CFGLR & PERIPHERAL_GPIO_TMS_MI_MASK) | PERIPHERAL_GPIO_TMS_MI_FIN_CFG))
#define DAP_SWD_TMS_MI_TO_AIN()                             (PERIPHERAL_GPIO_TMS_MI_IDX->CFGLR = ((PERIPHERAL_GPIO_TMS_MI_IDX->CFGLR & PERIPHERAL_GPIO_TMS_MI_MASK) | PERIPHERAL_GPIO_TMS_MI_AIN_CFG))
#else
#define DAP_SWD_TMS_MO_TO_OPP()                             (PERIPHERAL_GPIO_TMS_MO_IDX->CFGHR = ((PERIPHERAL_GPIO_TMS_MO_IDX->CFGHR & PERIPHERAL_GPIO_TMS_MO_MASK) | PERIPHERAL_GPIO_TMS_MO_OPP_CFG))
#define DAP_SWD_TMS_MO_TO_APP()                             (PERIPHERAL_GPIO_TMS_MO_IDX->CFGHR = ((PERIPHERAL_GPIO_TMS_MO_IDX->CFGHR & PERIPHERAL_GPIO_TMS_MO_MASK) | PERIPHERAL_GPIO_TMS_MO_APP_CFG))
#define DAP_SWD_TMS_MO_TO_AIN()                             (PERIPHERAL_GPIO_TMS_MO_IDX->CFGHR = ((PERIPHERAL_GPIO_TMS_MO_IDX->CFGHR & PERIPHERAL_GPIO_TMS_MO_MASK) | PERIPHERAL_GPIO_TMS_MO_AIN_CFG))
#define DAP_SWD_TMS_MI_TO_FIN()                             (PERIPHERAL_GPIO_TMS_MI_IDX->CFGHR = ((PERIPHERAL_GPIO_TMS_MI_IDX->CFGHR & PERIPHERAL_GPIO_TMS_MI_MASK) | PERIPHERAL_GPIO_TMS_MI_FIN_CFG))
#define DAP_SWD_TMS_MI_TO_AIN()                             (PERIPHERAL_GPIO_TMS_MI_IDX->CFGHR = ((PERIPHERAL_GPIO_TMS_MI_IDX->CFGHR & PERIPHERAL_GPIO_TMS_MI_MASK) | PERIPHERAL_GPIO_TMS_MI_AIN_CFG))

#endif
#define DAP_SWD_TMS_TO_HIGH()                               (PERIPHERAL_GPIO_TMS_MO_IDX->BSHR = PERIPHERAL_GPIO_TMS_MO_PIN)
#define DAP_SWD_TMS_TO_LOW()                                (PERIPHERAL_GPIO_TMS_MO_IDX->BCR = PERIPHERAL_GPIO_TMS_MO_PIN)
#define DAP_SWD_TMS_GET()                                   ((PERIPHERAL_GPIO_TMS_MO_IDX->OUTDR & PERIPHERAL_GPIO_TMS_MO_PIN) >> PERIPHERAL_GPIO_TMS_MO_BIT)
#define DAP_SWD_TMS_READ()                                  ((PERIPHERAL_GPIO_TMS_MI_IDX->INDR & PERIPHERAL_GPIO_TMS_MI_PIN) >> PERIPHERAL_GPIO_TMS_MI_BIT)
#if (PERIPHERAL_GPIO_TMS_MI_BIT < 8)
#define DAP_SWD_TMS_READ_0x80()                             ((PERIPHERAL_GPIO_TMS_MI_IDX->INDR & PERIPHERAL_GPIO_TMS_MI_PIN) << (7 - PERIPHERAL_GPIO_TMS_MI_BIT))
#else
#define DAP_SWD_TMS_READ_0x80()                             ((PERIPHERAL_GPIO_TMS_MI_IDX->INDR & PERIPHERAL_GPIO_TMS_MI_PIN) >> (PERIPHERAL_GPIO_TMS_MI_BIT - 7))
#endif

// SWD SPI
#define SWD_SPI_BASE                                        SPI1
#define SWD_SPI_RCC_EN()                                    (RCC->APB2PCENR |= RCC_SPI1EN)
#define SWD_SPI_RCC_DIS()                                   (RCC->APB2PCENR &= ~RCC_SPI1EN)

#define SWD_WRITE_DATA(data)                                (SWD_SPI_BASE->DATAR = data)
#define SWD_READ_DATA()                                     (SWD_SPI_BASE->DATAR)
#define SWD_WAIT_BUSY()                                     (SWD_SPI_BASE->STATR & SPI_STATR_BSY)


// JTAG
#define PERIPHERAL_GPIO_TCK_JTAG_IDX                        GPIOB
#define PERIPHERAL_GPIO_TCK_JTAG_PIN                        GPIO_BSHR_BS13
#define PERIPHERAL_GPIO_TCK_JTAG_BIT                        (13)
#define PERIPHERAL_GPIO_TCK_JTAG_MASK                       GPIO_CFG_MASK_PIN_13
#define PERIPHERAL_GPIO_TCK_JTAG_OPP_CFG                    GPIO_CFG_OPP_PIN_13
#define PERIPHERAL_GPIO_TCK_JTAG_APP_CFG                    GPIO_CFG_APP_PIN_13
#define PERIPHERAL_GPIO_TCK_JTAG_AIN_CFG                    GPIO_CFG_AIN_PIN_13
#define PERIPHERAL_GPIO_TCK_JTAG_RCC_EN()                   (RCC->APB2PCENR |= RCC_IOPBEN)

#define PERIPHERAL_GPIO_TDI_IDX                             GPIOB
#define PERIPHERAL_GPIO_TDI_PIN                             GPIO_BSHR_BS15
#define PERIPHERAL_GPIO_TDI_BIT                             (15)
#define PERIPHERAL_GPIO_TDI_MASK                            GPIO_CFG_MASK_PIN_15
#define PERIPHERAL_GPIO_TDI_OPP_CFG                         GPIO_CFG_OPP_PIN_15
#define PERIPHERAL_GPIO_TDI_APP_CFG                         GPIO_CFG_APP_PIN_15
#define PERIPHERAL_GPIO_TDI_AIN_CFG                         GPIO_CFG_AIN_PIN_15
#define PERIPHERAL_GPIO_TDI_RCC_EN()                        (RCC->APB2PCENR |= RCC_IOPBEN)

#define PERIPHERAL_GPIO_TDO_IDX                             GPIOB
#define PERIPHERAL_GPIO_TDO_PIN                             GPIO_BSHR_BS14
#define PERIPHERAL_GPIO_TDO_BIT                             (14)
#define PERIPHERAL_GPIO_TDO_MASK                            GPIO_CFG_MASK_PIN_14
#define PERIPHERAL_GPIO_TDO_FIN_CFG                         GPIO_CFG_FIN_PIN_14
#define PERIPHERAL_GPIO_TDO_AIN_CFG                         GPIO_CFG_AIN_PIN_14
#define PERIPHERAL_GPIO_TDO_RCC_EN()                        (RCC->APB2PCENR |= RCC_IOPBEN)

#define PERIPHERAL_GPIO_RST_IDX                             GPIOA
#define PERIPHERAL_GPIO_RST_PIN                             GPIO_BSHR_BS12
#define PERIPHERAL_GPIO_RST_BIT                             (12)
#define PERIPHERAL_GPIO_RST_MASK                            GPIO_CFG_MASK_PIN_12
#define PERIPHERAL_GPIO_RST_OPP_CFG                         GPIO_CFG_OPP_PIN_12
#define PERIPHERAL_GPIO_RST_AIN_CFG                         GPIO_CFG_AIN_PIN_12
#define PERIPHERAL_GPIO_RST_RCC_EN()                        (RCC->APB2PCENR |= RCC_IOPAEN)

#if (PERIPHERAL_GPIO_TCK_JTAG_BIT < 8)
#define DAP_JTAG_TCK_TO_OPP()                               (PERIPHERAL_GPIO_TCK_JTAG_IDX->CFGLR = ((PERIPHERAL_GPIO_TCK_JTAG_IDX->CFGLR & PERIPHERAL_GPIO_TCK_JTAG_MASK) | PERIPHERAL_GPIO_TCK_JTAG_OPP_CFG))
#define DAP_JTAG_TCK_TO_APP()                               (PERIPHERAL_GPIO_TCK_JTAG_IDX->CFGLR = ((PERIPHERAL_GPIO_TCK_JTAG_IDX->CFGLR & PERIPHERAL_GPIO_TCK_JTAG_MASK) | PERIPHERAL_GPIO_TCK_JTAG_APP_CFG))
#define DAP_JTAG_TCK_TO_AIN()                               (PERIPHERAL_GPIO_TCK_JTAG_IDX->CFGLR = ((PERIPHERAL_GPIO_TCK_JTAG_IDX->CFGLR & PERIPHERAL_GPIO_TCK_JTAG_MASK) | PERIPHERAL_GPIO_TCK_JTAG_AIN_CFG))
#else
#define DAP_JTAG_TCK_TO_OPP()                               (PERIPHERAL_GPIO_TCK_JTAG_IDX->CFGHR = ((PERIPHERAL_GPIO_TCK_JTAG_IDX->CFGHR & PERIPHERAL_GPIO_TCK_JTAG_MASK) | PERIPHERAL_GPIO_TCK_JTAG_OPP_CFG))
#define DAP_JTAG_TCK_TO_APP()                               (PERIPHERAL_GPIO_TCK_JTAG_IDX->CFGHR = ((PERIPHERAL_GPIO_TCK_JTAG_IDX->CFGHR & PERIPHERAL_GPIO_TCK_JTAG_MASK) | PERIPHERAL_GPIO_TCK_JTAG_APP_CFG))
#define DAP_JTAG_TCK_TO_AIN()                               (PERIPHERAL_GPIO_TCK_JTAG_IDX->CFGHR = ((PERIPHERAL_GPIO_TCK_JTAG_IDX->CFGHR & PERIPHERAL_GPIO_TCK_JTAG_MASK) | PERIPHERAL_GPIO_TCK_JTAG_AIN_CFG))
#endif
#define DAP_JTAG_TCK_TO_HIGH()                              (PERIPHERAL_GPIO_TCK_JTAG_IDX->BSHR = PERIPHERAL_GPIO_TCK_JTAG_PIN)
#define DAP_JTAG_TCK_TO_LOW()                               (PERIPHERAL_GPIO_TCK_JTAG_IDX->BCR = PERIPHERAL_GPIO_TCK_JTAG_PIN)
#define DAP_JTAG_TCK_GET()                                  ((PERIPHERAL_GPIO_TCK_JTAG_IDX->OUTDR & PERIPHERAL_GPIO_TCK_JTAG_PIN) >> PERIPHERAL_GPIO_TCK_JTAG_BIT)

#define DAP_JTAG_TMS_TO_OPP()                               DAP_SWD_TMS_MO_TO_OPP()
#define DAP_JTAG_TMS_TO_AIN()                               DAP_SWD_TMS_MO_TO_AIN()
#define DAP_JTAG_TMS_TO_HIGH()                              DAP_SWD_TMS_TO_HIGH()
#define DAP_JTAG_TMS_TO_LOW()                               DAP_SWD_TMS_TO_LOW()

#if (PERIPHERAL_GPIO_TDI_BIT < 8)
#define DAP_JTAG_TDI_TO_OPP()                               (PERIPHERAL_GPIO_TDI_IDX->CFGLR = ((PERIPHERAL_GPIO_TDI_IDX->CFGLR & PERIPHERAL_GPIO_TDI_MASK) | PERIPHERAL_GPIO_TDI_OPP_CFG))
#define DAP_JTAG_TDI_TO_APP()                               (PERIPHERAL_GPIO_TDI_IDX->CFGLR = ((PERIPHERAL_GPIO_TDI_IDX->CFGLR & PERIPHERAL_GPIO_TDI_MASK) | PERIPHERAL_GPIO_TDI_APP_CFG))
#define DAP_JTAG_TDI_TO_AIN()                               (PERIPHERAL_GPIO_TDI_IDX->CFGLR = ((PERIPHERAL_GPIO_TDI_IDX->CFGLR & PERIPHERAL_GPIO_TDI_MASK) | PERIPHERAL_GPIO_TDI_AIN_CFG))
#else
#define DAP_JTAG_TDI_TO_OPP()                               (PERIPHERAL_GPIO_TDI_IDX->CFGHR = ((PERIPHERAL_GPIO_TDI_IDX->CFGHR & PERIPHERAL_GPIO_TDI_MASK) | PERIPHERAL_GPIO_TDI_OPP_CFG))
#define DAP_JTAG_TDI_TO_APP()                               (PERIPHERAL_GPIO_TDI_IDX->CFGHR = ((PERIPHERAL_GPIO_TDI_IDX->CFGHR & PERIPHERAL_GPIO_TDI_MASK) | PERIPHERAL_GPIO_TDI_APP_CFG))
#define DAP_JTAG_TDI_TO_AIN()                               (PERIPHERAL_GPIO_TDI_IDX->CFGHR = ((PERIPHERAL_GPIO_TDI_IDX->CFGHR & PERIPHERAL_GPIO_TDI_MASK) | PERIPHERAL_GPIO_TDI_AIN_CFG))
#endif
#define DAP_JTAG_TDI_TO_HIGH()                              (PERIPHERAL_GPIO_TDI_IDX->BSHR = PERIPHERAL_GPIO_TDI_PIN)
#define DAP_JTAG_TDI_TO_LOW()                               (PERIPHERAL_GPIO_TDI_IDX->BCR = PERIPHERAL_GPIO_TDI_PIN)
#define DAP_JTAG_TDI_GET()                                  ((PERIPHERAL_GPIO_TDI_IDX->OUTDR & PERIPHERAL_GPIO_TDI_PIN) >> PERIPHERAL_GPIO_TDI_BIT)

#if (PERIPHERAL_GPIO_TDO_BIT < 8)
#define DAP_JTAG_TDO_TO_FIN()                               (PERIPHERAL_GPIO_TDO_IDX->CFGLR = ((PERIPHERAL_GPIO_TDO_IDX->CFGLR & PERIPHERAL_GPIO_TDO_MASK) | PERIPHERAL_GPIO_TDO_FIN_CFG))
#define DAP_JTAG_TDO_TO_AIN()                               (PERIPHERAL_GPIO_TDO_IDX->CFGLR = ((PERIPHERAL_GPIO_TDO_IDX->CFGLR & PERIPHERAL_GPIO_TDO_MASK) | PERIPHERAL_GPIO_TDO_AIN_CFG))
#else
#define DAP_JTAG_TDO_TO_FIN()                               (PERIPHERAL_GPIO_TDO_IDX->CFGHR = ((PERIPHERAL_GPIO_TDO_IDX->CFGHR & PERIPHERAL_GPIO_TDO_MASK) | PERIPHERAL_GPIO_TDO_FIN_CFG))
#define DAP_JTAG_TDO_TO_AIN()                               (PERIPHERAL_GPIO_TDO_IDX->CFGHR = ((PERIPHERAL_GPIO_TDO_IDX->CFGHR & PERIPHERAL_GPIO_TDO_MASK) | PERIPHERAL_GPIO_TDO_AIN_CFG))
#endif
#define DAP_JTAG_TDO_READ()                                 ((PERIPHERAL_GPIO_TDO_IDX->INDR & PERIPHERAL_GPIO_TDO_PIN) >> PERIPHERAL_GPIO_TDO_BIT)
#if (PERIPHERAL_GPIO_TDO_BIT < 8)
#define DAP_JTAG_TDO_READ_0x80()                            ((PERIPHERAL_GPIO_TDO_IDX->INDR & PERIPHERAL_GPIO_TDO_PIN) << (7 - PERIPHERAL_GPIO_TDO_BIT))
#else
#define DAP_JTAG_TDO_READ_0x80()                            ((PERIPHERAL_GPIO_TDO_IDX->INDR & PERIPHERAL_GPIO_TDO_PIN) >> (PERIPHERAL_GPIO_TDO_BIT - 7))
#endif

#if (PERIPHERAL_GPIO_RST_BIT < 8)
#define DAP_RST_TO_OPP()                                    (PERIPHERAL_GPIO_RST_IDX->CFGLR = ((PERIPHERAL_GPIO_RST_IDX->CFGLR & PERIPHERAL_GPIO_RST_MASK) | PERIPHERAL_GPIO_RST_OPP_CFG))
#define DAP_RST_TO_AIN()                                    (PERIPHERAL_GPIO_RST_IDX->CFGLR = ((PERIPHERAL_GPIO_RST_IDX->CFGLR & PERIPHERAL_GPIO_RST_MASK) | PERIPHERAL_GPIO_RST_AIN_CFG))
#else
#define DAP_RST_TO_OPP()                                    (PERIPHERAL_GPIO_RST_IDX->CFGHR = ((PERIPHERAL_GPIO_RST_IDX->CFGHR & PERIPHERAL_GPIO_RST_MASK) | PERIPHERAL_GPIO_RST_OPP_CFG))
#define DAP_RST_TO_AIN()                                    (PERIPHERAL_GPIO_RST_IDX->CFGHR = ((PERIPHERAL_GPIO_RST_IDX->CFGHR & PERIPHERAL_GPIO_RST_MASK) | PERIPHERAL_GPIO_RST_AIN_CFG))
#endif
#define DAP_RST_TO_HIGH()                                   (PERIPHERAL_GPIO_RST_IDX->BCR = PERIPHERAL_GPIO_RST_PIN)
#define DAP_RST_TO_LOW()                                    (PERIPHERAL_GPIO_RST_IDX->BSHR = PERIPHERAL_GPIO_RST_PIN)
#define DAP_RST_GET()                                       (((PERIPHERAL_GPIO_RST_IDX->OUTDR & PERIPHERAL_GPIO_RST_PIN) >> PERIPHERAL_GPIO_RST_BIT) ^ 1)

// JTAG SPI
#define JTAG_SPI_BASE                                       SPI2
#define JTAG_SPI_RCC_EN()                                   (RCC->APB1PCENR |= RCC_SPI2EN)
#define JTAG_SPI_RCC_DIS()                                  (RCC->APB1PCENR &= ~RCC_SPI2EN)

#define JTAG_WRITE_DATA(data)                               (JTAG_SPI_BASE->DATAR = data)
#define JTAG_READ_DATA()                                    (JTAG_SPI_BASE->DATAR)
#define JTAG_WAIT_BUSY()                                    (JTAG_SPI_BASE->STATR & SPI_STATR_BSY)

#endif /* __CH32F205_DAP_CONFIG_H__ */
