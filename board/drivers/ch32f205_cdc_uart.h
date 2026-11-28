#ifndef __CH32F205_CDC_UART_H__
#define __CH32F205_CDC_UART_H__

#include "ch32f20x.h"

#ifdef __cplusplus
extern "C"
{
#endif

// USART
#define PERIPHERAL_GPIO_USART_RX_IDX                        GPIOA
#define PERIPHERAL_GPIO_USART_RX_BIT                        (3)
#define PERIPHERAL_GPIO_USART_RX_PIN                        GPIO_BSHR_BS3
#define PERIPHERAL_GPIO_USART_RX_MASK                       GPIO_CFG_MASK_PIN_3
#define PERIPHERAL_GPIO_USART_RX_FIN_CFG                    GPIO_CFG_FIN_PIN_3
#define PERIPHERAL_GPIO_USART_RX_IPU_CFG                    GPIO_CFG_PIN_PIN_3
#define PERIPHERAL_GPIO_USART_RX_RCC_EN()                   (RCC->APB2PCENR |= RCC_IOPAEN)

#if (PERIPHERAL_GPIO_USART_RX_BIT < 8)
#define USART_RX_TO_FIN()                                   (PERIPHERAL_GPIO_USART_RX_IDX->CFGLR = ((PERIPHERAL_GPIO_USART_RX_IDX->CFGLR & PERIPHERAL_GPIO_USART_RX_MASK) | PERIPHERAL_GPIO_USART_RX_FIN_CFG))
#define USART_RX_TO_IPU()                                   do { PERIPHERAL_GPIO_USART_RX_IDX->CFGLR = ((PERIPHERAL_GPIO_USART_RX_IDX->CFGLR & PERIPHERAL_GPIO_USART_RX_MASK) | PERIPHERAL_GPIO_USART_RX_IPU_CFG); PERIPHERAL_GPIO_USART_RX_IDX->BSHR = PERIPHERAL_GPIO_USART_RX_PIN; } while (0)
#else
#define USART_RX_TO_FIN()                                   (PERIPHERAL_GPIO_USART_RX_IDX->CFGHR = ((PERIPHERAL_GPIO_USART_RX_IDX->CFGHR & PERIPHERAL_GPIO_USART_RX_MASK) | PERIPHERAL_GPIO_USART_RX_FIN_CFG))
#define USART_RX_TO_IPU()                                   do { PERIPHERAL_GPIO_USART_RX_IDX->CFGHR = ((PERIPHERAL_GPIO_USART_RX_IDX->CFGHR & PERIPHERAL_GPIO_USART_RX_MASK) | PERIPHERAL_GPIO_USART_RX_IPU_CFG); PERIPHERAL_GPIO_USART_RX_IDX->BSHR = PERIPHERAL_GPIO_USART_RX_PIN; } while (0)
#endif

#define PERIPHERAL_GPIO_USART_TX_IDX                        GPIOA
#define PERIPHERAL_GPIO_USART_TX_BIT                        (2)
#define PERIPHERAL_GPIO_USART_TX_MASK                       GPIO_CFG_MASK_PIN_2
#define PERIPHERAL_GPIO_USART_TX_APP_CFG                    GPIO_CFG_APP_PIN_2
#define PERIPHERAL_GPIO_USART_TX_RCC_EN()                   (RCC->APB2PCENR |= RCC_IOPAEN)

#if (PERIPHERAL_GPIO_USART_TX_BIT < 8)
#define USART_TX_TO_APP()                                   (PERIPHERAL_GPIO_USART_TX_IDX->CFGLR = ((PERIPHERAL_GPIO_USART_TX_IDX->CFGLR & PERIPHERAL_GPIO_USART_TX_MASK) | PERIPHERAL_GPIO_USART_TX_APP_CFG))
#else
#define USART_TX_TO_APP()                                   (PERIPHERAL_GPIO_USART_TX_IDX->CFGHR = ((PERIPHERAL_GPIO_USART_TX_IDX->CFGHR & PERIPHERAL_GPIO_USART_TX_MASK) | PERIPHERAL_GPIO_USART_TX_APP_CFG))
#endif

#define USART_BASE                                          USART2
#define USART_IRQ_VECTOR                                    USART2_IRQn
#define USART_IRQ_HANDLE                                    USART2_IRQHandler
#define USART_GET_IDLE_STATUS()                             (USART_BASE->STATR & USART_STATR_IDLE)
#define USART_CLR_IDLE_STATUS()                             ((void)USART_BASE->DATAR)
#define USART_RCC_EN()                                      (RCC->APB1PCENR |= RCC_USART2EN)

#define USART_DMA_RX                                        DMA1
#define USART_DMA_RX_CHANNEL                                DMA1_Channel6
#define USART_DMA_RX_VECTOR                                 DMA1_Channel6_IRQn
#define USART_DMA_RX_HANDLE                                 DMA1_Channel6_IRQHandler
#define USART_DMA_RX_GET_HALF_STATUS()                      (USART_DMA_RX->INTFR & DMA_HTIF6)
#define USART_DMA_RX_GET_FULL_STATUS()                      (USART_DMA_RX->INTFR & DMA_TCIF6)
#define USART_DMA_RX_CLR_HALF_STATUS()                      (USART_DMA_RX->INTFCR = DMA_CHTIF6)
#define USART_DMA_RX_CLR_FULL_STATUS()                      (USART_DMA_RX->INTFCR = DMA_CTCIF6)
#define USART_DMA_RX_GET_NUM()                              (USART_DMA_RX_CHANNEL->CNTR)
#define USART_DMA_RCC_EN()                                  (RCC->AHBPCENR |= RCC_DMA1EN) 

#define USART_DMA_TX                                        DMA1
#define USART_DMA_TX_CHANNEL                                DMA1_Channel7
#define USART_DMA_TX_VECTOR                                 DMA1_Channel7_IRQn
#define USART_DMA_TX_HANDLE                                 DMA1_Channel7_IRQHandler
#define USART_DMA_TX_EN()                                   (USART_DMA_TX_CHANNEL->CFGR |= DMA_CFGR1_EN)
#define USART_DMA_TX_DIS()                                  (USART_DMA_TX_CHANNEL->CFGR &= ~DMA_CFGR1_EN)
#define USART_DMA_TX_GET_STATUS()                           (USART_DMA_TX->INTFR & DMA_TCIF7)
#define USART_DMA_TX_CLR_STATUS()                           (USART_DMA_TX->INTFCR = DMA_CTCIF7)
#define USART_DMA_TX_BUFFER(addr)                           (USART_DMA_TX_CHANNEL->MADDR = addr)
#define USART_DMA_TX_NUM(len)                               (USART_DMA_TX_CHANNEL->CNTR = len)

#if (DAP_UART != 0)
    extern void usart_gpio_init(void);
    extern void usart_trans_init(void);
    extern void usart_dma_stop(void);
    extern void usart_send_break(void);
    extern void
    usart_param_config(uint32_t baudrate, uint8_t databits, uint8_t stopbits, uint8_t parity);
    extern void dma_param_config(uint8_t *rx_addr, uint32_t rx_len);
#endif

#ifdef __cplusplus
}
#endif

#endif
