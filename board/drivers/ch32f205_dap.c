/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2023-11-12     SecondHandCoder       first version.
 */

#include "ch32f205_dap.h"
#include "ch32f205_dap_config.h"
#include <stddef.h>
#include "ch32f205_clk.h"
#include "ch32f205_time.h"

/**
 * @brief Delay specified CPU cycles using DWT CYCCNT.
 *
 * @param cycles        Number of CPU cycles to wait.
 *
 * @return None.
 */
static void delay_dwt_cycles(uint32_t cycles)
{
    uint32_t start = DWT->CYCCNT;

    while ((uint32_t) (DWT->CYCCNT - start) < cycles)
        ;
}

#if (DAP_SWD != 0)

/* ARM Compiler V6 */
#if defined(__clang__)
void delay_swd_4500khz(void) __attribute__((optnone))
{
    __NOP();
    __NOP();
    __NOP();
}

/* ARM Compiler V5 */
#elif defined(__CC_ARM)
#pragma push
#pragma O0
void delay_swd_4500khz(void)
{
    __NOP();
    __NOP();
}
#pragma pop

/* GCC */
#elif defined(__GNUC__)
#pragma GCC push_options
#pragma GCC optimize("O0")
void delay_swd_4500khz(void)
{
    __NOP();
    __NOP();
}
#pragma GCC pop_options

/* IAR */
#elif defined(__IAR_SYSTEMS_ICC__)
#pragma optimize = none
void delay_swd_4500khz(void)
{
    __NOP();
    __NOP();
}
#else
#error "Unknown compiler for delay"
#endif

/**
 * @brief SWD 2.25 MHz half-period delay (~144 MHz SYSCLK).
 *
 * @return None.
 */
void delay_swd_2250khz(void)
{
    delay_dwt_cycles(20U);
}

/**
 * @brief SWD 1.125 MHz half-period delay (~144 MHz SYSCLK).
 *
 * @return None.
 */
void delay_swd_1125khz(void)
{
    delay_dwt_cycles(52U);
}

/**
 * @brief SWD 562.5 kHz half-period delay (~144 MHz SYSCLK).
 *
 * @return None.
 */
void delay_swd_562khz(void)
{
    delay_dwt_cycles(116U);
}

/**
 * @brief SWD interface GPIO rcc init.
 *
 * @return None.
 */
void dap_swd_gpio_init(void)
{
    PERIPHERAL_GPIO_TCK_SWD_RCC_EN();
    PERIPHERAL_GPIO_TMS_MO_RCC_EN();
    PERIPHERAL_GPIO_TMS_MI_RCC_EN();
    PERIPHERAL_GPIO_RST_RCC_EN();
}

/**
 * @brief SWD interface GPIO deinit, set GPIO to analog input.
 *
 * @return None.
 */
void dap_swd_gpio_deinit(void)
{
    DAP_SWD_TCK_TO_AIN();
    DAP_TCK_TO_IN();

    DAP_SWD_TMS_MO_TO_AIN();
    DAP_SWD_TMS_TO_IN();

    DAP_SWD_TMS_MI_TO_AIN();
    DAP_RST_TO_AIN();
}

/**
 * @brief SWD interface GPIO config, tck   - push-pull output high,
 *                                   tms-o - analog input,
 *                                   tms-i - floating input,
 *                                   reset - push-pull output high.
 *
 * @return None.
 */
void dap_swd_io_reconfig(void)
{
    DAP_SWD_TCK_TO_OPP();
    DAP_SWD_TCK_TO_HIGH();
    DAP_TCK_TO_OUT();

    DAP_SWD_TMS_MO_TO_AIN();
    DAP_SWD_TMS_TO_IN();

    DAP_SWD_TMS_MI_TO_FIN();

    DAP_RST_TO_OPP();
    DAP_RST_TO_HIGH();
}

#endif

#if (DAP_JTAG != 0)

/* ARM Compiler V6 */
#if defined(__clang__)
void delay_jtag_4500khz(void) __attribute__((optnone))
{
}

/* ARM Compiler V5 */
#elif defined(__CC_ARM)
#pragma push
#pragma O0
void delay_jtag_4500khz(void)
{
}
#pragma pop

/* GCC */
#elif defined(__GNUC__)
#pragma GCC push_options
#pragma GCC optimize("O0")
void delay_jtag_4500khz(void)
{
}
#pragma GCC pop_options

/* IAR */
#elif defined(__IAR_SYSTEMS_ICC__)
#pragma optimize = none
void delay_jtag_4500khz(void)
{
}

#else
#error "Unknown compiler for delay"
#endif

/**
 * @brief JTAG 2.25 MHz half-period delay (~144 MHz SYSCLK).
 *
 * @return None.
 */
void delay_jtag_2250khz(void)
{
    delay_dwt_cycles(18U);
}

/**
 * @brief JTAG 1.125 MHz half-period delay (~144 MHz SYSCLK).
 *
 * @return None.
 */
void delay_jtag_1125khz(void)
{
    delay_dwt_cycles(50U);
}

/**
 * @brief JTAG 562.5 kHz half-period delay (~144 MHz SYSCLK).
 *
 * @return None.
 */
void delay_jtag_562khz(void)
{
    delay_dwt_cycles(114U);
}

/**
 * @brief JTAG 281.25 kHz half-period delay (~144 MHz SYSCLK).
 *
 * @return None.
 */
void delay_jtag_281khz(void)
{
    delay_dwt_cycles(242U);
}

/**
 * @brief JTAG interface GPIO rcc init.
 *
 * @return None.
 */
void dap_jtag_gpio_init(void)
{
    PERIPHERAL_GPIO_TCK_JTAG_RCC_EN();
    PERIPHERAL_GPIO_TDI_RCC_EN();
    PERIPHERAL_GPIO_TDO_RCC_EN();
    PERIPHERAL_GPIO_RST_RCC_EN();
}

/**
 * @brief JTAG interface GPIO deinit, set GPIO to analog input.
 *
 * @return None.
 */
void dap_jtag_gpio_deinit(void)
{
    DAP_JTAG_TCK_TO_AIN();
    DAP_TCK_TO_IN();

    DAP_JTAG_TDI_TO_AIN();
    DAP_JTAG_TDI_TO_IN();

    DAP_JTAG_TDO_TO_AIN();
    DAP_JTAG_TMS_TO_AIN();
    DAP_JTAG_TMS_TO_IN();

    DAP_RST_TO_AIN();
}

/**
 * @brief JTAG interface GPIO config, tck   - push-pull output high,
 *                                    tdi   - push-pull output high,
 *                                    tdo   - floating input,
 *                                    tms   - push-pull output high,
 *                                    reset - push-pull output high.
 *
 * @return None.
 */
void dap_jtag_io_reconfig(void)
{
    DAP_JTAG_TCK_TO_OPP();
    DAP_JTAG_TCK_TO_HIGH();
    DAP_TCK_TO_OUT();

    DAP_JTAG_TDI_TO_OPP();
    DAP_JTAG_TDI_TO_HIGH();
    DAP_JTAG_TDI_TO_OUT();

    DAP_JTAG_TDO_TO_FIN();

    DAP_JTAG_TMS_TO_OPP();
    DAP_JTAG_TMS_TO_HIGH();
    DAP_JTAG_TMS_TO_OUT();

    DAP_RST_TO_OPP();
    DAP_RST_TO_HIGH();
}

#endif
/**
 * @brief DAP GPIO init, LED config, data transmission direction control pin config.
 *
 * @return None.
 */
void dap_gpio_init(void)
{
    // CON LED
    PERIPHERAL_LED_CON_RCC_EN();
    DAP_LED_CON_TO_OPP();
    DAP_LED_CON_SET_OFF();

    // STA_LED
    PERIPHERAL_LED_STA_RCC_EN();
    DAP_LED_STA_TO_OPP();
    DAP_LED_STA_SET_OFF();

    // CTRL0
    PERIPHERAL_CTRL0_RCC_EN();
    CTRL0_TO_OPP();
    DAP_TCK_TO_IN();

    // CTRL1
    PERIPHERAL_CTRL1_RCC_EN();
    CTRL1_TO_OPP();
    DAP_SWD_TMS_TO_IN();

    // CTRL2
    PERIPHERAL_CTRL2_RCC_EN();
    CTRL2_TO_OPP();
    DAP_JTAG_TDI_TO_IN();
}
