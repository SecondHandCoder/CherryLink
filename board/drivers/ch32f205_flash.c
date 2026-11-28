/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2023-11-22     SecondHandCoder       first version.
 * 2025-06-08     SecondHandCoder       fix alignment check, add write-verify.
 */

#include "ch32f205_flash.h"
#include "ch32f205_clk.h"
#include "ch32f205_memory.h"
#include "ch32f20x.h"

#include <stdbool.h>

#define FLASH_KEY1 ((uint32_t) 0x45670123)
#define FLASH_KEY2 ((uint32_t) 0xCDEF89AB)

#define ERASE_TIME_OUT   ((uint32_t) 0x000B0000)
#define PROGRAM_TIME_OUT ((uint32_t) 0x00005000)

/**
 * @brief Flash lock.
 *
 * @return None.
 */
void flash_lock(void)
{
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    FLASH->CTLR |= FLASH_CTLR_FAST_LOCK;
    FLASH->CTLR |= FLASH_CTLR_LOCK;
    if (!primask)
    {
        __enable_irq();
    }
}

/**
 * @brief Flash unlock.
 *
 * @return None.
 */
void flash_unlock(void)
{
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    FLASH->KEYR = FLASH_KEY1;
    FLASH->KEYR = FLASH_KEY2;

    FLASH->MODEKEYR = FLASH_KEY1;
    FLASH->MODEKEYR = FLASH_KEY2;
    if (!primask)
    {
        __enable_irq();
    }
}

/**
 * @brief Fast flash progam.
 *
 * @param addr         Flash address to data write to (must be 256-byte aligned).
 * @param buf          A point of data write.
 *
 * @return 0 : success, 1 : error.
 */
uint16_t flash_program_256byte(uint32_t addr, uint32_t *buf)
{
    uint8_t size = 64;
    uint32_t timeout = 0;
    uint32_t saved_hpre = 0;
    uint32_t primask;
    bool need_div = false;

    if (addr & (CHIP_FLASH_PAGE_SIZE - 1))
        return 1;

    primask = __get_PRIMASK();
    __disable_irq();

    /* Save and configure HCLK divider for high frequency (>120MHz) */
    if (SystemCoreClock > 120000000)
    {
        saved_hpre = RCC->CFGR0 & RCC_HPRE;
        RCC->CFGR0 = (RCC->CFGR0 & ~RCC_HPRE) | RCC_HPRE_DIV2;
        need_div = true;
    }

    FLASH->CTLR |= FLASH_CTLR_PAGE_PG;
    timeout = PROGRAM_TIME_OUT;
    while ((FLASH->STATR & FLASH_STATR_BSY) && (timeout--))
        ;
    if (timeout == 0)
    {
        FLASH->CTLR &= ~FLASH_CTLR_PAGE_PG;
        if (need_div)
            RCC->CFGR0 = (RCC->CFGR0 & ~RCC_HPRE) | saved_hpre;
        if (!primask)
            __enable_irq();
        return 1;
    }
    timeout = PROGRAM_TIME_OUT;
    while ((FLASH->STATR & FLASH_STATR_WR_BSY) && (timeout--))
        ;
    if (timeout == 0)
    {
        FLASH->CTLR &= ~FLASH_CTLR_PAGE_PG;
        if (need_div)
            RCC->CFGR0 = (RCC->CFGR0 & ~RCC_HPRE) | saved_hpre;
        if (!primask)
            __enable_irq();
        return 1;
    }

    while (size)
    {
        *(volatile uint32_t *) addr = *(uint32_t *) buf;
        addr += 4;
        buf += 1;
        size -= 1;
        timeout = PROGRAM_TIME_OUT;
        while ((FLASH->STATR & FLASH_STATR_WR_BSY) && (timeout--))
            ;
        if (timeout == 0)
        {
            FLASH->CTLR &= ~FLASH_CTLR_PAGE_PG;
            if (need_div)
                RCC->CFGR0 = (RCC->CFGR0 & ~RCC_HPRE) | saved_hpre;
            if (!primask)
                __enable_irq();
            return 1;
        }
    }

    FLASH->CTLR |= FLASH_CTLR_PG_STRT;
    timeout = PROGRAM_TIME_OUT;
    while ((FLASH->STATR & FLASH_STATR_BSY) && (timeout--))
        ;
    if (timeout == 0)
    {
        FLASH->CTLR &= ~FLASH_CTLR_PAGE_PG;
        if (need_div)
            RCC->CFGR0 = (RCC->CFGR0 & ~RCC_HPRE) | saved_hpre;
        if (!primask)
            __enable_irq();
        return 1;
    }
    FLASH->CTLR &= ~FLASH_CTLR_PAGE_PG;

    if (need_div)
        RCC->CFGR0 = (RCC->CFGR0 & ~RCC_HPRE) | saved_hpre;
    if (!primask)
        __enable_irq();

    return 0;
}

/**
 * @brief Fast flash erase.
 *
 * @param addr         Flash address to data erase (must be 256-byte aligned).
 *
 * @return 0 : success, 1 : error.
 */
uint16_t flash_erase_256byte(uint32_t addr)
{
    uint32_t timeout = 0;
    uint32_t saved_hpre = 0;
    uint32_t primask;
    bool need_div = false;

    if (addr & (CHIP_FLASH_PAGE_SIZE - 1))
        return 1;

    primask = __get_PRIMASK();
    __disable_irq();

    /* Save and configure HCLK divider for high frequency (>120MHz) */
    if (SystemCoreClock > 120000000)
    {
        saved_hpre = RCC->CFGR0 & RCC_HPRE;
        RCC->CFGR0 = (RCC->CFGR0 & ~RCC_HPRE) | RCC_HPRE_DIV2;
        need_div = true;
    }

    FLASH->CTLR |= FLASH_CTLR_PAGE_ER;
    FLASH->ADDR = addr;
    FLASH->CTLR |= FLASH_CTLR_STRT;
    timeout = ERASE_TIME_OUT;
    while ((FLASH->STATR & FLASH_STATR_BSY) && (timeout--))
        ;
    if (timeout == 0)
    {
        FLASH->CTLR &= ~FLASH_CTLR_PAGE_ER;
        if (need_div)
            RCC->CFGR0 = (RCC->CFGR0 & ~RCC_HPRE) | saved_hpre;
        if (!primask)
            __enable_irq();
        return 1;
    }
    FLASH->CTLR &= ~FLASH_CTLR_PAGE_ER;

    if (need_div)
        RCC->CFGR0 = (RCC->CFGR0 & ~RCC_HPRE) | saved_hpre;
    if (!primask)
        __enable_irq();

    return 0;
}

/**
 * @brief Verify flash content against buffer.
 *
 * @param addr         Flash address to verify (must be 256-byte aligned).
 * @param buf          Expected data buffer.
 *
 * @return 0 : match, 1 : mismatch or error.
 */
uint16_t flash_verify_256byte(uint32_t addr, uint32_t *buf)
{
    uint8_t size = 64;

    if (addr & (CHIP_FLASH_PAGE_SIZE - 1))
        return 1;

    while (size)
    {
        if (*(volatile uint32_t *) addr != *buf)
            return 1;
        addr += 4;
        buf += 1;
        size -= 1;
    }

    return 0;
}
