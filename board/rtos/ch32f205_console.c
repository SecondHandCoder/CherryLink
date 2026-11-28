/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-11-26     SecondHandCoder       RT-Thread serial driver for debug FinSH on USART2.
 */

#include "ch32f205_console.h"
#include <rtthread.h>
#include <rthw.h>

#ifdef RT_USING_SERIAL

#include <rtdevice.h>
#include "ch32f205_cdc_uart.h"
#include "ch32f205_dap_config.h"
#include "ch32f205_clk.h"

struct ch32_uart_hw
{
    USART_TypeDef *instance;
    IRQn_Type irq;
};

static struct ch32_uart_hw s_debug_uart_hw = {
    .instance = USART_BASE,
    .irq = USART_IRQ_VECTOR,
};

static struct rt_serial_device s_debug_serial;

/**
 * @brief Configure USART2 baudrate, frame format, and GPIO pins for debug console.
 *
 * @param serial Pointer to RT-Thread serial device.
 * @param cfg    Pointer to serial configuration structure.
 *
 * @return RT_EOK on success.
 */
static rt_err_t ch32_uart_configure(struct rt_serial_device *serial, struct serial_configure *cfg)
{
    struct ch32_uart_hw *uart = (struct ch32_uart_hw *) serial->parent.user_data;
    uint32_t integer_div;
    uint32_t fractional_div;
    uint32_t tmpreg;

    RT_ASSERT(serial != RT_NULL);
    RT_ASSERT(cfg != RT_NULL);

    PERIPHERAL_GPIO_USART_RX_RCC_EN();
    PERIPHERAL_GPIO_USART_TX_RCC_EN();
    PERIPHERAL_CTRL3_RCC_EN();
    USART_RCC_EN();

    USART_RX_TO_FIN();
    USART_TX_TO_APP();
    CTRL3_TO_OPP();
    DAP_USB_CDC_TO_OUT();

    uart->instance->CTLR1 &= ~USART_CTLR1_UE;

    if (uart->instance == USART1)
    {
        integer_div = (25U * Pclk2Clock) / (4U * cfg->baud_rate);
    }
    else
    {
        integer_div = (25U * Pclk1Clock) / (4U * cfg->baud_rate);
    }

    tmpreg = (integer_div / 100U) << 4;
    fractional_div = integer_div - (100U * (tmpreg >> 4));
    tmpreg |= ((((fractional_div * 16U) + 50U) / 100U) & 0x0FU);
    uart->instance->BRR = (uint16_t) tmpreg;

    uart->instance->CTLR1 &= ~(USART_CTLR1_M | USART_CTLR1_PS | USART_CTLR1_PCE);
    if (cfg->parity == PARITY_ODD)
    {
        uart->instance->CTLR1 |= USART_CTLR1_M | USART_CTLR1_PCE | USART_CTLR1_PS;
    }
    else if (cfg->parity == PARITY_EVEN)
    {
        uart->instance->CTLR1 |= USART_CTLR1_M | USART_CTLR1_PCE;
    }
    else if (cfg->data_bits == DATA_BITS_9)
    {
        uart->instance->CTLR1 |= USART_CTLR1_M;
    }

    uart->instance->CTLR2 &= ~USART_CTLR2_STOP;
    if (cfg->stop_bits == STOP_BITS_2)
    {
        uart->instance->CTLR2 |= USART_CTLR2_STOP_1;
    }

    uart->instance->CTLR3 = 0;
    uart->instance->CTLR1 |= USART_CTLR1_RE | USART_CTLR1_TE | USART_CTLR1_UE;

    return RT_EOK;
}

/**
 * @brief Control USART2 interrupt enable/disable state.
 *
 * @param serial Pointer to RT-Thread serial device.
 * @param cmd    RT-Thread device control command.
 * @param arg    Command argument (e.g. RT_DEVICE_FLAG_INT_RX).
 *
 * @return RT_EOK on success.
 */
static rt_err_t ch32_uart_control(struct rt_serial_device *serial, int cmd, void *arg)
{
    struct ch32_uart_hw *uart = (struct ch32_uart_hw *) serial->parent.user_data;
    rt_uint32_t ctrl_arg = (rt_uint32_t) arg;

    RT_ASSERT(serial != RT_NULL);

    switch (cmd)
    {
        case RT_DEVICE_CTRL_CLR_INT:
            if (ctrl_arg & RT_DEVICE_FLAG_INT_RX)
            {
                uart->instance->CTLR1 &= ~USART_CTLR1_RXNEIE;
                NVIC_DisableIRQ(uart->irq);
            }
            break;

        case RT_DEVICE_CTRL_SET_INT:
            if (ctrl_arg & RT_DEVICE_FLAG_INT_RX)
            {
                uart->instance->CTLR1 |= USART_CTLR1_RXNEIE;
                NVIC_SetPriority(uart->irq, 5);
                NVIC_EnableIRQ(uart->irq);
            }
            break;

        default:
            break;
    }

    return RT_EOK;
}

/**
 * @brief Transmit a single character over USART2 (blocking).
 *
 * @param serial Pointer to RT-Thread serial device.
 * @param c      Character to transmit.
 *
 * @return Always returns 1.
 */
static int ch32_uart_putc(struct rt_serial_device *serial, char c)
{
    struct ch32_uart_hw *uart = (struct ch32_uart_hw *) serial->parent.user_data;

    while ((uart->instance->STATR & USART_STATR_TXE) == 0)
    {
    }
    uart->instance->DATAR = (uint16_t) ((uint8_t) c);

    return 1;
}

/**
 * @brief Non-blocking read of one character from USART2.
 *
 * @param serial Pointer to RT-Thread serial device.
 *
 * @return Received byte (0..255), or -1 if RX buffer is empty.
 */
static int ch32_uart_getc(struct rt_serial_device *serial)
{
    struct ch32_uart_hw *uart = (struct ch32_uart_hw *) serial->parent.user_data;

    if ((uart->instance->STATR & USART_STATR_RXNE) != 0)
    {
        return (int) (uart->instance->DATAR & 0xFFU);
    }

    return -1;
}

static const struct rt_uart_ops s_ch32_uart_ops = {
    .configure = ch32_uart_configure,
    .control = ch32_uart_control,
    .putc = ch32_uart_putc,
    .getc = ch32_uart_getc,
    .dma_transmit = RT_NULL,
};

/**
 * @brief USART2 interrupt handler for debug console RX.
 *
 * @return None.
 */
void USART_IRQ_HANDLE(void)
{
    rt_interrupt_enter();

    if ((USART_BASE->STATR & USART_STATR_RXNE) != 0)
    {
        rt_hw_serial_isr(&s_debug_serial, RT_SERIAL_EVENT_RX_IND);
    }
    else if ((USART_BASE->STATR & USART_STATR_ORE) != 0)
    {
        /* Clear overrun error by reading STATR (already read) then DATAR */
        (void) USART_BASE->DATAR;
    }

    rt_interrupt_leave();
}

/**
 * @brief Initialize and register debug UART device and bind system console.
 *
 * @return RT_EOK on success.
 */
int rt_hw_debug_uart_init(void)
{
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;

    s_debug_serial.ops = &s_ch32_uart_ops;
    s_debug_serial.config = config;

    rt_hw_serial_register(&s_debug_serial,
                          RT_CONSOLE_DEVICE_NAME,
                          RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX,
                          &s_debug_uart_hw);

#ifdef RT_USING_CONSOLE
    rt_console_set_device(RT_CONSOLE_DEVICE_NAME);
#endif

    return RT_EOK;
}

#endif /* RT_USING_SERIAL */
