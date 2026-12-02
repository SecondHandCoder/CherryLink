/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2023-11-22     SecondHandCoder       first version.
 */

#include "ch32f205_time.h"
#include "ch32f205_clk.h"

/**
 * @brief DAP timestamp (TIM2 + TIM3 32-bit cascade @ 144 MHz) init.
 *
 * @return None.
 */
void dap_timestamp_init(void)
{
    RCC->APB1PCENR |= RCC_TIM2EN | RCC_TIM3EN;

    TIM2->CTLR1 = 0U;
    TIM3->CTLR1 = 0U;
    TIM2->CTLR2 = 0U;
    TIM3->CTLR2 = 0U;
    TIM2->SMCFGR = 0U;
    TIM3->SMCFGR = 0U;

    /* TIM2: low 16 bits, free-running at 144 MHz (2 * PCLK1) */
    TIM2->PSC = 0U;
    TIM2->ATRLR = 0xFFFFU;
    TIM2->SWEVGR = TIM_UG;
    TIM2->INTFR = 0U;
    TIM2->CNT = 0U;
    TIM2->CTLR2 = TIM_MMS_1; /* MMS = 010: Update event outputs TRGO */

    /* TIM3: high 16 bits, clocked by TIM2 TRGO via ITR1 (TS = 001, SMS = 111) */
    TIM3->PSC = 0U;
    TIM3->ATRLR = 0xFFFFU;
    TIM3->SWEVGR = TIM_UG;
    TIM3->INTFR = 0U;
    TIM3->CNT = 0U;
    TIM3->SMCFGR = TIM_TS_0 | TIM_SMS;

    /* Enable slave TIM3 before master TIM2 */
    TIM3->CTLR1 = TIM_CEN;
    TIM2->CTLR1 = TIM_CEN;
}

/**
 * @brief Microsecond delay.
 *
 * @param us            Time delay unit microsecond.
 *
 * @return None.
 */
void rt_hw_us_delay(rt_uint32_t us)
{
    uint32_t start = dap_get_cur_tick();
    uint32_t ticks = us * (SystemCoreClock / 1000000U);

    // max 29.826S
    while ((uint32_t)(dap_get_cur_tick() - start) < ticks)
        ;
}

/**
 * @brief Microsecond no blocking delay.
 *
 * @param pre_ticks     Delay start tick.
 * @param us            Time delay unit microsecond.
 *
 * @return true if timed out, false otherwise.
 */
bool dap_wait_us_noblock(uint32_t pre_ticks, uint32_t us)
{
    uint32_t ticks = us * (SystemCoreClock / 1000000U);

    return ((uint32_t)(dap_get_cur_tick() - pre_ticks) >= ticks);
}
