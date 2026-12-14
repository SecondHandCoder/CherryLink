/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-12-14     SecondHandCoder       unified application LED status and activity manager.
 */

#include "app_led.h"
#include "ch32f205_dap_config.h"
#include <rthw.h>
#include <rtthread.h>

#define APP_LED_TICK_MS         20U
#define APP_LED_ACT_ON_TICKS    2U  /* 40 ms on */
#define APP_LED_ACT_GUARD_TICKS 3U  /* 60 ms off -> 10 Hz steady blink under load */
#define APP_LED_PROG_HALF_TICKS 13U /* 260 ms half-period -> ~2 Hz slow blink */

#define APP_LED_ACT_IDLE  0U
#define APP_LED_ACT_ON    1U
#define APP_LED_ACT_GUARD 2U

static struct rt_timer s_led_timer;
static volatile uint8_t s_dap_connected = 0U;
static volatile uint8_t s_dap_running = 0U;
static volatile uint8_t s_prog_active = 0U;
static volatile uint8_t s_act_pending = 0U;
static volatile uint8_t s_act_state = APP_LED_ACT_IDLE;
static volatile uint8_t s_act_ticks = 0U;
static volatile uint8_t s_prog_blink_on = 0U;
static volatile uint8_t s_prog_blink_ticks = 0U;

/**
 * @brief Drive CON_LED and STA_LED hardware pins according to current state.
 */
static void app_led_apply_hw(void)
{
    uint8_t con_on;
    uint8_t sta_on;

    if (s_prog_active != 0U)
    {
        con_on = s_prog_blink_on;
    }
    else if (s_dap_connected != 0U)
    {
        con_on = 1U;
    }
    else
    {
        con_on = 0U;
    }

    if (s_act_state == APP_LED_ACT_ON)
    {
        sta_on = 1U;
    }
    else if (s_act_state == APP_LED_ACT_GUARD)
    {
        sta_on = 0U;
    }
    else
    {
        sta_on = ((s_dap_connected != 0U) && (s_dap_running != 0U)) ? 1U : 0U;
    }

    if (con_on != 0U)
    {
        DAP_LED_CON_SET_ON();
    }
    else
    {
        DAP_LED_CON_SET_OFF();
    }

    if (sta_on != 0U)
    {
        DAP_LED_STA_SET_ON();
    }
    else
    {
        DAP_LED_STA_SET_OFF();
    }
}

/**
 * @brief Periodic 20 ms hard-timer callback updating mode slow-blink and activity pulse state.
 *
 * @param parameter Unused timer argument.
 */
static void app_led_timer_cb(void *parameter)
{
    (void)parameter;

    if (s_prog_active != 0U)
    {
        s_prog_blink_ticks++;
        if (s_prog_blink_ticks >= APP_LED_PROG_HALF_TICKS)
        {
            s_prog_blink_ticks = 0U;
            s_prog_blink_on ^= 1U;
        }
    }

    switch (s_act_state)
    {
        case APP_LED_ACT_IDLE:
            if (s_act_pending != 0U)
            {
                s_act_pending = 0U;
                s_act_state = APP_LED_ACT_ON;
                s_act_ticks = APP_LED_ACT_ON_TICKS;
            }
            break;

        case APP_LED_ACT_ON:
            if (s_act_ticks > 0U)
            {
                s_act_ticks--;
            }
            if (s_act_ticks == 0U)
            {
                s_act_state = APP_LED_ACT_GUARD;
                s_act_ticks = APP_LED_ACT_GUARD_TICKS;
            }
            break;

        case APP_LED_ACT_GUARD:
            if (s_act_ticks > 0U)
            {
                s_act_ticks--;
            }
            if (s_act_ticks == 0U)
            {
                if (s_act_pending != 0U)
                {
                    s_act_pending = 0U;
                    s_act_state = APP_LED_ACT_ON;
                    s_act_ticks = APP_LED_ACT_ON_TICKS;
                }
                else
                {
                    s_act_state = APP_LED_ACT_IDLE;
                }
            }
            break;

        default:
            s_act_state = APP_LED_ACT_IDLE;
            s_act_ticks = 0U;
            break;
    }

    app_led_apply_hw();
}

/**
 * @brief Initialize LED state machine and start the 20 ms periodic timer.
 */
void app_led_init(void)
{
    rt_base_t level = rt_hw_interrupt_disable();

    s_dap_connected = 0U;
    s_dap_running = 0U;
    s_prog_active = 0U;
    s_act_pending = 0U;
    s_act_state = APP_LED_ACT_IDLE;
    s_act_ticks = 0U;
    s_prog_blink_on = 0U;
    s_prog_blink_ticks = 0U;
    app_led_apply_hw();
    rt_hw_interrupt_enable(level);

    rt_timer_init(&s_led_timer,
                  "led",
                  app_led_timer_cb,
                  RT_NULL,
                  rt_tick_from_millisecond(APP_LED_TICK_MS),
                  RT_TIMER_FLAG_PERIODIC | RT_TIMER_FLAG_HARD_TIMER);
    rt_timer_start(&s_led_timer);
}

/**
 * @brief Update CMSIS-DAP connection state (clearing connected also clears running).
 *
 * @param connected Non-zero when connected, 0 when disconnected.
 */
void app_led_set_dap_connected(uint8_t connected)
{
    rt_base_t level = rt_hw_interrupt_disable();

    s_dap_connected = (connected != 0U) ? 1U : 0U;
    if (s_dap_connected == 0U)
    {
        s_dap_running = 0U;
    }
    app_led_apply_hw();
    rt_hw_interrupt_enable(level);
}

/**
 * @brief Update CMSIS-DAP target running indicator state.
 *
 * @param running Non-zero when target is running, 0 when halted/stopped.
 */
void app_led_set_dap_running(uint8_t running)
{
    rt_base_t level = rt_hw_interrupt_disable();

    s_dap_running = (running != 0U) ? 1U : 0U;
    app_led_apply_hw();
    rt_hw_interrupt_enable(level);
}

/**
 * @brief Update serial/voice programmer active state (2 Hz slow blink on CON_LED).
 *
 * @param active Non-zero when programmer bus is active, 0 on exit.
 */
void app_led_set_prog_active(uint8_t active)
{
    rt_base_t level = rt_hw_interrupt_disable();

    if (active != 0U)
    {
        if (s_prog_active == 0U)
        {
            s_prog_active = 1U;
            s_prog_blink_on = 1U;
            s_prog_blink_ticks = 0U;
        }
    }
    else
    {
        s_prog_active = 0U;
        s_prog_blink_on = 0U;
        s_prog_blink_ticks = 0U;
    }
    app_led_apply_hw();
    rt_hw_interrupt_enable(level);
}

/**
 * @brief Signal bus/transfer activity for STA_LED blink (ISR and thread safe).
 */
void app_led_activity(void)
{
    s_act_pending = 1U;
}

/**
 * @brief Clear all LED states immediately on USB reset or disconnect.
 */
void app_led_on_usb_reset(void)
{
    rt_base_t level = rt_hw_interrupt_disable();

    s_dap_connected = 0U;
    s_dap_running = 0U;
    s_prog_active = 0U;
    s_act_pending = 0U;
    s_act_state = APP_LED_ACT_IDLE;
    s_act_ticks = 0U;
    s_prog_blink_on = 0U;
    s_prog_blink_ticks = 0U;
    app_led_apply_hw();
    rt_hw_interrupt_enable(level);
}
