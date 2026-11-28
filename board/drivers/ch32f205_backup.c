/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2023-11-22     SecondHandCoder       first version.
 */

#include "ch32f205_backup.h"
#include "ch32f20x.h"

/**
 * @brief Get back up data.
 *
 * @return Back up data.
 */
uint16_t get_backup_data(void)
{
    uint32_t apb1_en = RCC->APB1PCENR;
    uint16_t value;

    RCC->APB1PCENR = apb1_en | RCC_BKPEN | RCC_PWREN;
    value = BKP->DATAR1;
    RCC->APB1PCENR = apb1_en;
    return value;
}

/**
 * @brief Set back up data.
 *
 * @param word         Back up data.
 *
 * @return None.
 */
void set_backup_data(uint16_t word)
{
    uint32_t apb1_en = RCC->APB1PCENR;
    uint32_t pwr_ctlr;

    RCC->APB1PCENR = apb1_en | RCC_BKPEN | RCC_PWREN;
    pwr_ctlr = PWR->CTLR;
    PWR->CTLR = pwr_ctlr | PWR_CTLR_DBP;
    BKP->DATAR1 = word;
    if ((pwr_ctlr & PWR_CTLR_DBP) == 0U)
    {
        PWR->CTLR &= ~PWR_CTLR_DBP;
    }
    RCC->APB1PCENR = apb1_en;
}
