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
 * @brief DAP timestamp(DWT) init.
 *
 * @return None.
 */
void dap_timestamp_init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL &= ~DWT_CTRL_CYCCNTENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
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
    uint32_t start = DWT->CYCCNT;
    uint32_t ticks = us * (SystemCoreClock / 1000000U);

    // max 29.826S
    while ((uint32_t) (DWT->CYCCNT - start) < ticks)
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

    return ((uint32_t) (DWT->CYCCNT - pre_ticks) >= ticks);
}
