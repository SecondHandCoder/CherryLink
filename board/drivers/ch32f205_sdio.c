/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2025-06-08     SecondHandCoder       first version.
 * 2026-04-29   SecondHandCoder       stripped to low-level register API only;
 *                                    high-level workflow moved to usb_sdcard.c.
 */

#include "ch32f205_sdio.h"
#include "ch32f205_time.h"
#include "rtthread.h"

/* Card-ready flag set by usb_sdcard.c after successful init. */
static volatile uint8_t sd_card_ready;

/* Command helpers */

/**
 * @brief Send a raw SDIO command to the card.
 *
 * @param cmdindex  Command index (e.g. SD_CMD_GO_IDLE_STATE).
 * @param waitresp  Response type: SDIO_CMD_WAITRESP_NO / SHORT / LONG.
 * @param arg       Command argument.
 */
void sdio_send_cmd(uint8_t cmdindex, uint32_t waitresp, uint32_t arg)
{
    SDIO->ICR = SDIO_STATIC_CMD_FLAGS;
    SDIO->ARG = arg;
    SDIO->CMD = SDIO_CMD_CMDINDEX_VALUE(cmdindex) | waitresp | SDIO_CMD_CPSM_EN;
}

/**
 * @brief Wait for a command to be sent (used for no-response commands like CMD0).
 *
 * @param timeout_ms  Timeout in milliseconds.
 * @retval SD_OK if command sent, SD_CMD_RSP_TIMEOUT on timeout.
 */
SD_Error sdio_cmd_sent_wait(uint32_t timeout_ms)
{
    uint32_t tick_start = rt_tick_get();
    uint32_t spin = 0;

    while ((SDIO->STA & SDIO_STA_CMDSENT) == 0)
    {
        if (rt_tick_get() - tick_start >= rt_tick_from_millisecond(timeout_ms))
        {
            SDIO->ICR = SDIO_STATIC_CMD_FLAGS;
            return SD_CMD_RSP_TIMEOUT;
        }
        if (spin < 4096U)
        {
            spin++;
        }
        else
        {
            rt_thread_mdelay(1);
        }
    }

    SDIO->ICR = SDIO_STATIC_CMD_FLAGS;
    return SD_OK;
}

/**
 * @brief Wait for a command response (short or long), with timeout and error detection.
 *
 * @param timeout_ms  Timeout in milliseconds.
 * @retval SD_OK on success, SD_CMD_CRC_FAIL or SD_CMD_RSP_TIMEOUT on error.
 */
SD_Error sdio_cmd_resp_wait(uint32_t timeout_ms)
{
    uint32_t tick_start = rt_tick_get();
    uint32_t spin = 0;

    while (1)
    {
        uint32_t sta = SDIO->STA;

        if (sta & SDIO_STA_CMDREND)
        {
            SDIO->ICR = SDIO_STATIC_CMD_FLAGS;
            return SD_OK;
        }
        if (sta & SDIO_STA_CCRCFAIL)
        {
            SDIO->ICR = SDIO_STATIC_CMD_FLAGS;
            return SD_CMD_CRC_FAIL;
        }
        if (sta & SDIO_STA_CTIMEOUT)
        {
            SDIO->ICR = SDIO_STATIC_CMD_FLAGS;
            return SD_CMD_RSP_TIMEOUT;
        }
        if (rt_tick_get() - tick_start >= rt_tick_from_millisecond(timeout_ms))
        {
            SDIO->ICR = SDIO_STATIC_CMD_FLAGS;
            return SD_CMD_RSP_TIMEOUT;
        }

        if (spin < 4096U)
        {
            spin++;
        }
        else
        {
            rt_thread_mdelay(1);
        }
    }
}

/**
 * @brief Send an SD application command (CMD55 prefix + command).
 *
 * @param rca        Relative card address for CMD55, or 0 before CMD3.
 * @param cmdindex   Application command index.
 * @param arg        Command argument.
 * @param timeout_ms Timeout in milliseconds.
 * @retval SD_OK on success, error code otherwise.
 */
SD_Error sdio_send_app_cmd(uint32_t rca, uint8_t cmdindex, uint32_t arg, uint32_t timeout_ms)
{
    SD_Error err;

    sdio_send_cmd(SD_CMD_APP_CMD, SDIO_CMD_WAITRESP_SHORT, rca);
    err = sdio_cmd_resp_wait(timeout_ms);
    if (err != SD_OK)
        return err;

    sdio_send_cmd(cmdindex, SDIO_CMD_WAITRESP_SHORT, arg);
    return sdio_cmd_resp_wait(timeout_ms);
}

/* GPIO / RCC */

/**
 * @brief Configure SDIO pins (CLK, D0-D3, CMD) as alternate-function push-pull.
 */
void sdio_gpio_init(void)
{
    PERIPHERAL_GPIO_SDIO_CLK_RCC_EN();
    PERIPHERAL_GPIO_SDIO_D0_RCC_EN();
    PERIPHERAL_GPIO_SDIO_D1_RCC_EN();
    PERIPHERAL_GPIO_SDIO_D2_RCC_EN();
    PERIPHERAL_GPIO_SDIO_D3_RCC_EN();
    PERIPHERAL_GPIO_SDIO_CMD_RCC_EN();

    SDIO_CLK_TO_APP();
    SDIO_D0_TO_APP();
    SDIO_D1_TO_APP();
    SDIO_D2_TO_APP();
    SDIO_D3_TO_APP();
    SDIO_CMD_TO_APP();
}

/**
 * @brief Reset SDIO pins (CLK, D0-D3, CMD) to analog input to avoid back-powering card.
 */
void sdio_gpio_deinit(void)
{
    SDIO_CLK_TO_AIN();
    SDIO_D0_TO_AIN();
    SDIO_D1_TO_AIN();
    SDIO_D2_TO_AIN();
    SDIO_D3_TO_AIN();
    SDIO_CMD_TO_AIN();
}

/**
 * @brief Enable SDIO and DMA2 peripheral clocks.
 */
void sdio_trans_init(void)
{
    SDIO_RCC_EN();
    SDIO_DMA_RCC_EN();
}

/* Clock / parameter control */

/**
 * @brief Configure SDIO peripheral with minimum divider clock for card initialisation.
 */
void sdio_param_init(void)
{
    /* Power on SDIO clock domain first, wait >= 7 HCLK / 3 SDIOCLK before CLKCR write. */
    SDIO->POWER = SDIO_POWER_PWRCTRL_ON;
    rt_hw_us_delay(10);

    /* Max 8-bit CLKDIV = 255 (~560 kHz at 144 MHz HCLK), enable clock in single write. */
    SDIO->CLKCR = (255U & SDIO_CLKCR_CLKDIV_MASK) | SDIO_CLKCR_NEGEDGE_RISE | SDIO_CLKCR_WIDBUS_1b |
                  SDIO_CLKCR_CLKEN;
    SDIO->ICR = SDIO_STATIC_FLAGS | SDIO_ICR_STBITERRC;

    /* Deliver >74 clock cycles for reliable card power-on / hotplug entry. */
    rt_thread_mdelay(5);
}

/**
 * @brief Reset all SDIO registers to power-off state.
 */
void sdio_param_deinit(void)
{
    SDIO->CLKCR = 0;
    rt_hw_us_delay(10);
    SDIO->POWER = 0;
    SDIO->ARG = 0;
    SDIO->CMD = 0;
    SDIO->DTIMER = 0;
    SDIO->DLEN = 0;
    SDIO->DCTRL = 0;
    SDIO->ICR = SDIO_STATIC_FLAGS | SDIO_ICR_STBITERRC;
    SDIO->MASK = 0;
}

/**
 * @brief Set SDIO clock frequency. SDIO_CK = HCLK / (CLKDIV + 2), HCLK = 144 MHz.
 *
 * @param freq_hz  Target clock frequency in Hz. 0 is ignored.
 */
void sdio_set_clock(uint32_t freq_hz)
{
    uint32_t div;
    uint32_t clkdiv;
    uint32_t tmpreg;

    if (freq_hz == 0)
        return;

    div = (144000000U + freq_hz - 1U) / freq_hz;
    if (div <= 2U)
        clkdiv = 0U;
    else
        clkdiv = div - 2U;

    if (clkdiv > 255U)
        clkdiv = 255U;

    tmpreg = SDIO->CLKCR & ~(SDIO_CLKCR_CLKDIV_MASK | SDIO_CLKCR_CLKEN);
    SDIO->CLKCR = tmpreg;
    rt_hw_us_delay(5);
    SDIO->CLKCR = tmpreg | (clkdiv & SDIO_CLKCR_CLKDIV_MASK) | SDIO_CLKCR_CLKEN;
    rt_hw_us_delay(10);
}

/* Card-ready flag accessor */

/**
 * @brief Return whether the SD card has been successfully initialised.
 *
 * @retval 1 if card ready, 0 otherwise.
 */
uint8_t sdio_is_card_ready(void)
{
    return sd_card_ready;
}

/**
 * @brief Set the card-ready flag (called by usb_sdcard.c after successful init).
 *
 * @param ready  1 to mark ready, 0 to clear.
 */
void sdio_set_card_ready(uint8_t ready)
{
    sd_card_ready = ready;
}
