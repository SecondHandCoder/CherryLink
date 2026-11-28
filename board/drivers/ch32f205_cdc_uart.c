/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-04-29     SecondHandCoder       extracted from ch32f205_dap.c.
 */

#include "ch32f205_cdc_uart.h"
#include "ch32f205_dap_config.h"
#include "ch32f205_dap.h"
#include "ch32f205_clk.h"

#if (DAP_UART != 0)

/**
 * @brief Initialize USART GPIO pins and CTRL3 level-shifter direction.
 */
void usart_gpio_init(void)
{
    PERIPHERAL_GPIO_USART_RX_RCC_EN();
    PERIPHERAL_GPIO_USART_TX_RCC_EN();
    PERIPHERAL_CTRL3_RCC_EN();

    USART_RX_TO_IPU();
    USART_TX_TO_APP();
    CTRL3_TO_OPP();
    DAP_USB_CDC_TO_OUT();
}

/**
 * @brief Enable USART and DMA1 peripheral clocks.
 */
void usart_trans_init(void)
{
    USART_RCC_EN();
    USART_DMA_RCC_EN();
}

/**
 * @brief Safely stop USART DMA channels, wait for active TX completion, and disable USART.
 */
void usart_dma_stop(void)
{
    uint32_t timeout = 100000U;

    USART_DMA_RX_CHANNEL->CFGR &= ~(DMA_CFGR1_EN | DMA_CFGR1_HTIE | DMA_CFGR1_TCIE);
    USART_DMA_TX_CHANNEL->CFGR &= ~(DMA_CFGR1_EN | DMA_CFGR1_TCIE);
    USART_DMA_RX->INTFCR = DMA_CGIF6 | DMA_CGIF7;

    USART_BASE->CTLR1 &= ~USART_CTLR1_IDLEIE;
    USART_BASE->CTLR3 &= ~(USART_CTLR3_DMAR | USART_CTLR3_DMAT);

    if ((USART_BASE->CTLR1 & (USART_CTLR1_UE | USART_CTLR1_TE)) == (USART_CTLR1_UE | USART_CTLR1_TE))
    {
        while (((USART_BASE->STATR & USART_STATR_TC) == 0U) && (timeout > 0U))
        {
            timeout--;
        }
    }

    USART_BASE->CTLR1 &= ~USART_CTLR1_UE;
    (void)USART_BASE->STATR;
    (void)USART_BASE->DATAR;
}

/**
 * @brief Transmit a serial break frame on the USART TX pin.
 */
void usart_send_break(void)
{
    if (USART_BASE->CTLR1 & USART_CTLR1_UE)
    {
        USART_BASE->CTLR1 |= USART_CTLR1_SBK;
    }
}

/**
 * @brief Configure USART baudrate, word length, stop bits, parity, and interrupts.
 *
 * @param baudrate Target baud rate in bps (0 falls back to 115200).
 * @param databits Data bits (7, 8, or 9).
 * @param stopbits CDC stop bits encoding (0 = 1, 1 = 1.5, 2 = 2).
 * @param parity   CDC parity encoding (0 = none, 1 = odd, 2 = even).
 */
void usart_param_config(uint32_t baudrate, uint8_t databits, uint8_t stopbits, uint8_t parity)
{
    uint32_t pclk;
    uint32_t tmpreg;
    uint32_t ctlr1;

    if (baudrate == 0U)
    {
        baudrate = 115200U;
    }

    pclk = (USART_BASE == USART1) ? Pclk2Clock : Pclk1Clock;

    USART_BASE->CTLR1 &=
        ~(USART_CTLR1_UE | USART_CTLR1_IDLEIE | USART_CTLR1_M | USART_CTLR1_PS | USART_CTLR1_PCE);
    USART_BASE->CTLR3 &= ~(USART_CTLR3_DMAR | USART_CTLR3_DMAT);

    ctlr1 = USART_BASE->CTLR1;

    {
        uint32_t max_baud = pclk / 16U;

        if (baudrate > max_baud)
        {
            baudrate = max_baud;
        }
        tmpreg = (pclk + (baudrate / 2U)) / baudrate;
        if (tmpreg < 16U)
        {
            tmpreg = 16U;
        }
        else if (tmpreg > 0xFFFFU)
        {
            tmpreg = 0xFFFFU;
        }
    }
    USART_BASE->BRR = (uint16_t)tmpreg;

    if (parity == 1U)
    {
        ctlr1 |= USART_CTLR1_PCE | USART_CTLR1_PS;
        if (databits == 8U)
        {
            ctlr1 |= USART_CTLR1_M;
        }
    }
    else if (parity == 2U)
    {
        ctlr1 |= USART_CTLR1_PCE;
        if (databits == 8U)
        {
            ctlr1 |= USART_CTLR1_M;
        }
    }
    else
    {
        if (databits == 9U)
        {
            ctlr1 |= USART_CTLR1_M;
        }
    }

    USART_BASE->CTLR2 &= ~USART_CTLR2_STOP;
    if (stopbits == 1U)
    {
        USART_BASE->CTLR2 |= 0x3000U;
    }
    else if (stopbits == 2U)
    {
        USART_BASE->CTLR2 |= 0x2000U;
    }

    ctlr1 |= USART_CTLR1_RE | USART_CTLR1_TE | USART_CTLR1_UE;
    USART_BASE->CTLR1 = (uint16_t)ctlr1;

    (void)USART_BASE->STATR;
    (void)USART_BASE->DATAR;

    USART_BASE->CTLR1 |= USART_CTLR1_IDLEIE;
    USART_BASE->CTLR3 |= USART_CTLR3_DMAR | USART_CTLR3_DMAT;

    NVIC_SetPriority(USART_IRQ_VECTOR, 4);
    NVIC_EnableIRQ(USART_IRQ_VECTOR);
}

/**
 * @brief Configure circular RX DMA and oneshot TX DMA for USART.
 *
 * @param rx_addr Pointer to circular RX buffer.
 * @param rx_len  Size of circular RX buffer in bytes.
 */
void dma_param_config(uint8_t *rx_addr, uint32_t rx_len)
{
    USART_DMA_RX_CHANNEL->CFGR = 0U;
    USART_DMA_TX_CHANNEL->CFGR = 0U;
    USART_DMA_RX->INTFCR = DMA_CGIF6 | DMA_CGIF7;

    USART_DMA_RX_CHANNEL->CFGR =
        DMA_CFGR1_MINC | DMA_CFGR1_CIRC | DMA_CFGR1_HTIE | DMA_CFGR1_TCIE | DMA_CFGR1_PL;
    USART_DMA_RX_CHANNEL->CNTR = rx_len;
    USART_DMA_RX_CHANNEL->PADDR = (uint32_t)(&USART_BASE->DATAR);
    USART_DMA_RX_CHANNEL->MADDR = (uint32_t)rx_addr;

    NVIC_SetPriority(USART_DMA_RX_VECTOR, 4);
    NVIC_EnableIRQ(USART_DMA_RX_VECTOR);
    USART_DMA_RX_CHANNEL->CFGR |= DMA_CFGR1_EN;

    USART_DMA_TX_CHANNEL->CFGR = DMA_CFGR1_MINC | DMA_CFGR1_DIR | DMA_CFGR1_TCIE | DMA_CFGR1_PL;
    USART_DMA_TX_CHANNEL->CNTR = 0U;
    USART_DMA_TX_CHANNEL->PADDR = (uint32_t)(&USART_BASE->DATAR);
    USART_DMA_TX_CHANNEL->MADDR = 0U;

    NVIC_SetPriority(USART_DMA_TX_VECTOR, 5);
    NVIC_EnableIRQ(USART_DMA_TX_VECTOR);
}

#endif
