/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2025-6-17     SecondHandCoder       first version.
 */

#include "usb_sdcard.h"
#include "app_led.h"
#include "ch32f205_sdio.h"
#include "ch32f205_time.h"
#include "ch32f205_config.h"
#include "usbd_msc.h"
#include "rtthread.h"
#include "completion.h"

#define SDIO_ALL_DATA_FLAGS (SDIO_STATIC_DATA_FLAGS | SDIO_ICR_STBITERRC)

#ifdef DEBUG
#define SD_LOG(...) rt_kprintf(__VA_ARGS__)
#else
#define SD_LOG(...) ((void)0)
#endif

/* USB sdio info */
typedef struct
{
    uint8_t cd_status;
    rt_sem_t sdio_exti_sem;
} usb_sdio_info_t;

typedef enum
{
    SDIO_STREAM_NONE = 0,
    SDIO_STREAM_READ,
    SDIO_STREAM_WRITE
} sdio_stream_dir_t;

static usb_sdio_info_t usb_sdio_info;

/* SDIO global state */
SD_CardInfo g_sd_cardinfo;
static uint32_t s_sdio_rca;

/* ISR to thread completion for DMA transfers. */
static struct rt_completion s_sdio_comp;
static volatile SD_Error s_transfer_err;
static uint8_t s_card_write_busy = 0U;
static uint8_t s_sd_high_speed = 0U;
static uint8_t s_probing_clk = 0U;
static uint32_t s_sdio_cur_freq = 0U;
static uint8_t s_hotplug_fail_count = 0U;
static volatile sdio_stream_dir_t s_stream_dir = SDIO_STREAM_NONE;
static uint32_t s_stream_next_lba = 0U;

static SD_Error sdio_read_blocks_unlocked(uint8_t *buf, uint32_t start_block, uint32_t nblocks);
static SD_Error sdio_write_blocks_unlocked(uint8_t *buf, uint32_t start_block, uint32_t nblocks);
static SD_Error sdio_retry_xfer_unlocked(rt_bool_t is_write, uint8_t *buf, uint32_t sector,
                                         uint32_t nblocks, SD_Error first_err);
static void sdio_stream_abort_unlocked(void);

/* Mutex serialising SDIO register/DMA access between the MSC thread
 * (sector read/write) and the hotplug/main threads (init/deinit).
 * Static object: no heap allocation, no failure path (heap is tight). */
static struct rt_mutex s_sdio_mutex;
static uint8_t s_sdio_mutex_inited = 0;

static void sdio_mutex_ensure_init(void)
{
    if (!s_sdio_mutex_inited)
    {
        rt_mutex_init(&s_sdio_mutex, "sdio_mtx", RT_IPC_FLAG_FIFO);
        s_sdio_mutex_inited = 1;
    }
}

void usbd_msc_get_cap(uint8_t busid, uint8_t lun, uint32_t *block_num, uint32_t *block_size)
{
    (void)busid;
    (void)lun;

    *block_size = SDIO_BLOCKSIZE;
    *block_num = sdio_is_card_ready() ? g_sd_cardinfo.CardCapacity : 0;
}

int usbd_msc_sector_read(uint8_t busid, uint8_t lun, uint32_t sector, uint8_t *buffer,
                         uint32_t length)
{
    SD_Error err;
    uint32_t nblocks;

    (void)busid;
    (void)lun;

    if ((length == 0U) || ((length % SDIO_BLOCKSIZE) != 0U))
    {
        SD_LOG("MSC RD invalid len=%lu lba=%lu\n",
               (unsigned long)length,
               (unsigned long)sector);
        return -1;
    }

    nblocks = length / SDIO_BLOCKSIZE;
    app_led_activity();
    rt_mutex_take(&s_sdio_mutex, RT_WAITING_FOREVER);
    err = sdio_read_blocks_unlocked(buffer, sector, nblocks);
    if (err != SD_OK)
        err = sdio_retry_xfer_unlocked(RT_FALSE, buffer, sector, nblocks, err);
    rt_mutex_release(&s_sdio_mutex);
    if (err != SD_OK)
    {
        SD_LOG("MSC RD err=%d lba=%lu len=%lu\n",
               (int)err,
               (unsigned long)sector,
               (unsigned long)length);
        return -1;
    }
    return 0;
}

int usbd_msc_sector_write(uint8_t busid, uint8_t lun, uint32_t sector, uint8_t *buffer,
                          uint32_t length)
{
    SD_Error err;
    uint32_t nblocks;

    (void)busid;
    (void)lun;

    if ((length == 0U) || ((length % SDIO_BLOCKSIZE) != 0U))
    {
        SD_LOG("MSC WR invalid len=%lu lba=%lu\n",
               (unsigned long)length,
               (unsigned long)sector);
        return -1;
    }

    nblocks = length / SDIO_BLOCKSIZE;
    app_led_activity();
    rt_mutex_take(&s_sdio_mutex, RT_WAITING_FOREVER);
    err = sdio_write_blocks_unlocked(buffer, sector, nblocks);
    if (err != SD_OK)
        err = sdio_retry_xfer_unlocked(RT_TRUE, buffer, sector, nblocks, err);
    rt_mutex_release(&s_sdio_mutex);
    if (err != SD_OK)
    {
        SD_LOG("MSC WR err=%d lba=%lu len=%lu\n",
               (int)err,
               (unsigned long)sector,
               (unsigned long)length);
        return -1;
    }
    return 0;
}

static rt_bool_t usb_sdio_card_inserted(void)
{
    return (PERIPHERAL_GPIO_SDIO_CD_IDX->INDR & (1U << PERIPHERAL_GPIO_SDIO_CD_BIT)) == 0;
}

static uint32_t sdio_bswap32(uint32_t value)
{
    return ((value & 0x000000FFU) << 24) | ((value & 0x0000FF00U) << 8) |
           ((value & 0x00FF0000U) >> 8) | ((value & 0xFF000000U) >> 24);
}

static uint32_t sdio_get_resp_bits(const uint32_t resp[4], uint8_t start_bit, uint8_t bit_count)
{
    uint32_t value = 0;
    uint8_t i;

    for (i = 0; i < bit_count; i++)
    {
        uint8_t bit = start_bit - i;
        value <<= 1;
        value |= (resp[(127U - bit) / 32U] >> (bit & 31U)) & 1U;
    }

    return value;
}

static SD_Error sdio_cmd_resp_wait_no_crc(uint32_t timeout_ms)
{
    uint32_t tick_start = rt_tick_get();
    uint32_t spin = 0;

    while (1)
    {
        uint32_t sta = SDIO->STA;

        if (sta & (SDIO_STA_CMDREND | SDIO_STA_CCRCFAIL))
        {
            SDIO->ICR = SDIO_STATIC_CMD_FLAGS;
            return SD_OK;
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

void EXTI15_10_IRQHandler(void)
{
    rt_interrupt_enter();

    if (EXTI->INTFR & EXTI_INTF_INTF11)
    {
        EXTI->INTFR = EXTI_INTF_INTF11;
        if (usb_sdio_info.sdio_exti_sem != RT_NULL)
            rt_sem_release(usb_sdio_info.sdio_exti_sem);
    }

    rt_interrupt_leave();
}

/**
 * @brief Debounce card-detect pin state over ~50 ms (5 consecutive 10 ms samples).
 *
 * @param expected_state  1 for inserted, 0 for removed.
 * @retval RT_TRUE if the pin holds expected_state stably, RT_FALSE otherwise.
 */
static rt_bool_t usb_sdio_debounce_state(uint8_t expected_state)
{
    uint8_t stable_count = 0U;

    for (uint8_t iter = 0U; iter < 20U; iter++)
    {
        uint8_t cur_state;

        rt_thread_mdelay(10);
        cur_state = usb_sdio_card_inserted() ? 1U : 0U;
        if (cur_state == expected_state)
        {
            stable_count++;
            if (stable_count >= 5U)
                return RT_TRUE;
        }
        else
        {
            stable_count = 0U;
        }
    }

    return RT_FALSE;
}

/**
 * @brief Wait for card power/contacts to settle while checking every 20 ms that
 *        the card remains inserted.
 *
 * @param settle_ms  Total settle time in milliseconds.
 * @retval RT_TRUE if card stays inserted throughout, RT_FALSE if removed.
 */
static rt_bool_t usb_sdio_wait_settle_inserted(uint32_t settle_ms)
{
    uint32_t elapsed = 0U;

    while (elapsed < settle_ms)
    {
        uint32_t step = (settle_ms - elapsed > 20U) ? 20U : (settle_ms - elapsed);

        rt_thread_mdelay(step);
        if (!usb_sdio_card_inserted())
            return RT_FALSE;
        elapsed += step;
    }

    return RT_TRUE;
}

static void usb_sdio_hot_plug_thread(void *arg)
{
    (void)arg;

    while (1)
    {
        (void)rt_sem_take(usb_sdio_info.sdio_exti_sem, rt_tick_from_millisecond(250));
        while (rt_sem_trytake(usb_sdio_info.sdio_exti_sem) == RT_EOK)
        {
        }

        uint8_t cur_inserted = usb_sdio_card_inserted() ? 1U : 0U;

        if ((cur_inserted == 0U) &&
            ((usb_sdio_info.cd_status != 0U) || sdio_is_card_ready() ||
             (s_hotplug_fail_count != 0U)))
        {
            if (usb_sdio_debounce_state(0U))
            {
                usb_sdio_info.cd_status = 0U;
                s_hotplug_fail_count = 0U;
                sdio_deinit();
                usbd_msc_update_cap(0);
                SD_LOG("SD hotplug: removed\n");
            }
        }
        else if ((cur_inserted == 1U) && (!sdio_is_card_ready()) &&
                 (s_hotplug_fail_count < 10U))
        {
            uint32_t settle_ms = (s_hotplug_fail_count == 0U) ? 150U : 200U;

            if (!usb_sdio_debounce_state(1U))
                continue;

            if (!usb_sdio_wait_settle_inserted(settle_ms))
                continue;

            sdio_init();
            if (sdio_is_card_ready())
            {
                sdio_get_card_info();
                usb_sdio_info.cd_status = 1U;
                s_hotplug_fail_count = 0U;
                usbd_msc_update_cap(0);
                SD_LOG("SD hotplug: ready blk=%lu\n",
                       (unsigned long)g_sd_cardinfo.CardCapacity);
            }
            else
            {
                sdio_deinit();
                usb_sdio_info.cd_status = 0U;
                s_hotplug_fail_count++;
                usbd_msc_update_cap(0);
                SD_LOG("SD hotplug: init retry %u failed\n",
                       (unsigned int)s_hotplug_fail_count);
            }
        }
    }
}

/**
 * @brief Configure EXTI interrupt for SD card detect pin (PA11).
 */
void usb_sdcard_cd_pin_exit_config(void)
{
    AFIO->EXTICR[PERIPHERAL_GPIO_SDIO_CD_BIT >> 2] &= ((uint16_t) (~AFIO_EXTICR3_EXTI11));
    AFIO->EXTICR[PERIPHERAL_GPIO_SDIO_CD_BIT >> 2] |= AFIO_EXTICR3_EXTI11_PA;

    EXTI->INTENR |= EXTI_INTENR_MR11;
    EXTI->RTENR |= EXTI_RTENR_TR11;
    EXTI->FTENR |= EXTI_FTENR_TR11;
    EXTI->INTFR = EXTI_INTF_INTF11;

    NVIC_SetPriority(EXTI15_10_IRQn, 6);
    NVIC_EnableIRQ(EXTI15_10_IRQn);
}
/**
 * @brief Configure SD card detect pin as pull-up input.
 */

void usb_sdcard_cd_pin_config(void)
{
    PERIPHERAL_GPIO_SDIO_CD_RCC_EN();
    PERIPHERAL_GPIO_SDIO_AFIO_RCC_EN();
    SDIO_CD_TO_PIN();
    SDIO_CD_TO_UP();
}

/**
 * @brief Early SD card init: CD pin, static SDIO mutex, and boot-time card
 *        detection. Runs before usb_interface_init() so the MSC class caches
 *        the real card capacity. Allocates nothing from the heap.
 */
void usb_sdcard_preinit(void)
{
    usb_sdcard_cd_pin_config();
    rt_hw_us_delay(100);
    sdio_mutex_ensure_init();

    /* PA11 is the dedicated active-low card-detect pin (USB uses PB6/PB7). */
    if (usb_sdio_card_inserted())
    {
        sdio_init();
        if (sdio_is_card_ready())
        {
            usb_sdio_info.cd_status = 1U;
            sdio_get_card_info();
        }
        else
        {
            usb_sdio_info.cd_status = 0U;
            sdio_deinit();
        }
    }
    else
    {
        usb_sdio_info.cd_status = 0U;
        sdio_set_card_ready(0);
    }
}

/**
 * @brief Initialise SD card hotplug detection threads. Runs after USB init:
 *        these threads are an enhancement and may degrade gracefully if the
 *        heap cannot satisfy their stacks, while the usbd_msc thread must win
 *        the heap race (its creation loops forever on failure).
 */
void usb_sdcard_init(void)
{
    rt_thread_t tid;

    usb_sdio_info.sdio_exti_sem = rt_sem_create("sdio_exti", 0, RT_IPC_FLAG_FIFO);
    RT_ASSERT(usb_sdio_info.sdio_exti_sem != RT_NULL);

    tid = rt_thread_create("sdio_hot_plug", usb_sdio_hot_plug_thread, RT_NULL, 1024, 5, 10);
    if (tid != RT_NULL)
        rt_thread_startup(tid);

    usb_sdcard_cd_pin_exit_config();
}

/**
 * @brief SDIO interrupt handler — signals DMA/data completion via rt_completion.
 */
void SDIO_IRQHandler(void)
{
    uint32_t sta = SDIO->STA;

    rt_interrupt_enter();

    if (sta & (SDIO_STA_DCRCFAIL | SDIO_STA_DTIMEOUT | SDIO_STA_RXOVERR | SDIO_STA_TXUNDERR |
               SDIO_STA_STBITERR))
    {
        if (sta & SDIO_STA_DCRCFAIL)
            s_transfer_err = SD_DATA_CRC_FAIL;
        else if (sta & SDIO_STA_DTIMEOUT)
            s_transfer_err = SD_DATA_TIMEOUT;
        else if (sta & SDIO_STA_RXOVERR)
            s_transfer_err = SD_RX_OVERRUN;
        else if (sta & SDIO_STA_TXUNDERR)
            s_transfer_err = SD_TX_UNDERRUN;
        else
            s_transfer_err = SD_START_BIT_ERR;

        SDIO->ICR = SDIO_ALL_DATA_FLAGS;
        SDIO->MASK = 0;
        SDIO_DMA_CHANNEL->CFGR &= ~(DMA_CFGR1_TCIE | DMA_CFGR1_TEIE);
        DMA2->INTFCR = DMA_CGIF4;
        rt_completion_done(&s_sdio_comp);
    }
    else if (sta & SDIO_STA_DATAEND)
    {
        SDIO->ICR = SDIO_ALL_DATA_FLAGS;
        SDIO->MASK = 0;
        SDIO_DMA_CHANNEL->CFGR &= ~(DMA_CFGR1_TCIE | DMA_CFGR1_TEIE);
        DMA2->INTFCR = DMA_CGIF4;
        s_transfer_err = SD_OK;
        rt_completion_done(&s_sdio_comp);
    }
    else
    {
        SD_LOG("SDIO_IRQ_SPURIOUS STA=%08lx MASK=%08lx\n",
               (unsigned long)sta,
               (unsigned long)SDIO->MASK);
        SDIO->MASK = 0;
        SDIO->ICR = SDIO_ALL_DATA_FLAGS | SDIO_STATIC_CMD_FLAGS;
    }

    rt_interrupt_leave();
}

/**
 * @brief DMA2 Channel4 interrupt handler — signals per-chunk DMA completion during streaming.
 */
void SDIO_DMA_IRQ_HANDLE(void)
{
    uint32_t isr = DMA2->INTFR;

    rt_interrupt_enter();

    DMA2->INTFCR = DMA_CGIF4;
    SDIO_DMA_CHANNEL->CFGR &= ~(DMA_CFGR1_TCIE | DMA_CFGR1_TEIE);

    if (isr & DMA_TEIF4)
    {
        s_transfer_err = SD_ERROR;
        rt_completion_done(&s_sdio_comp);
    }
    else if (isr & DMA_TCIF4)
    {
        rt_completion_done(&s_sdio_comp);
    }

    rt_interrupt_leave();
}

/**
 * @brief Wait for DMA/SDIO completion in 50 ms slices so card removal aborts fast.
 *
 * @param timeout_ms  Total timeout in milliseconds.
 * @retval SD_OK on completion, SD_NOT_CONFIGURED if card removed, SD_DATA_TIMEOUT on timeout.
 */
static SD_Error sdio_wait_completion(uint32_t timeout_ms)
{
    uint32_t tick_start = rt_tick_get();
    uint32_t total_ticks = rt_tick_from_millisecond(timeout_ms);
    uint32_t slice_ticks = rt_tick_from_millisecond(50);

    if (slice_ticks == 0U)
        slice_ticks = 1U;

    while (1)
    {
        uint32_t elapsed = rt_tick_get() - tick_start;
        uint32_t remain;
        uint32_t slice;

        if (elapsed >= total_ticks)
            return SD_DATA_TIMEOUT;

        remain = total_ticks - elapsed;
        slice = (remain > slice_ticks) ? slice_ticks : remain;
        if (rt_completion_wait(&s_sdio_comp, (rt_int32_t)slice) == RT_EOK)
            return SD_OK;

        if (!s_probing_clk && !usb_sdio_card_inserted())
            return SD_NOT_CONFIGURED;
    }
}

/**
 * @brief Step SDIO clock down one tier on CRC/FIFO/start-bit transfer errors.
 *
 * @retval RT_TRUE if clock was lowered, RT_FALSE if already at minimum fallback tier.
 */
static rt_bool_t sdio_step_down_clock_unlocked(void)
{
    static const uint32_t fallback_freqs[] = {36000000U, 24000000U, 18000000U, 12000000U};
    uint32_t old_freq = s_sdio_cur_freq;
    uint32_t next_freq = 0U;

    if ((old_freq == 0U) || (old_freq > fallback_freqs[0]))
    {
        next_freq = fallback_freqs[0];
    }
    else
    {
        for (uint32_t i = 0U; i < sizeof(fallback_freqs) / sizeof(fallback_freqs[0]); i++)
        {
            if (fallback_freqs[i] < old_freq)
            {
                next_freq = fallback_freqs[i];
                break;
            }
        }
    }

    if (next_freq == 0U)
        return RT_FALSE;

    sdio_set_clock(next_freq);
    rt_hw_us_delay(50);
    s_sdio_cur_freq = next_freq;
    (void)old_freq;
    SD_LOG("SDIO clk fallback: %lu -> %lu Hz\n",
           (unsigned long)old_freq,
           (unsigned long)next_freq);
    return RT_TRUE;
}

/**
 * @brief Wait until card releases DAT0 and CMD13 confirms READY_FOR_DATA.
 *
 * @retval SD_OK on ready, SD_NOT_CONFIGURED if removed, SD_ERROR on timeout.
 */
static SD_Error sdio_wait_card_ready(void)
{
    uint32_t tick_start = rt_tick_get();
    uint32_t timeout_ticks = rt_tick_from_millisecond(SDIO_TRANS_TIMEOUT_MS);
    uint32_t spin = 0U;

    while ((PERIPHERAL_GPIO_SDIO_D0_IDX->INDR & (1U << PERIPHERAL_GPIO_SDIO_D0_BIT)) == 0U)
    {
        if (!usb_sdio_card_inserted())
            return SD_NOT_CONFIGURED;
        if ((rt_tick_get() - tick_start) >= timeout_ticks)
            return SD_ERROR;
        if (spin < 128U)
            spin++;
        else
            rt_thread_mdelay(1);
    }

    spin = 0U;
    while (1)
    {
        if (!usb_sdio_card_inserted())
            return SD_NOT_CONFIGURED;

        sdio_send_cmd(SD_CMD_SEND_STATUS, SDIO_CMD_WAITRESP_SHORT, s_sdio_rca);
        if (sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS) == SD_OK)
        {
            uint32_t resp = SDIO->RESP1;
            uint32_t state = (resp >> 9) & 0x0FU;

            if ((resp & 0x00000100U) && (state != 6U) && (state != 7U))
                return SD_OK;
        }

        if ((rt_tick_get() - tick_start) >= timeout_ticks)
            return SD_ERROR;

        if (spin < 64U)
            spin++;
        else
            rt_thread_mdelay(1);
    }
}

/**
 * @brief Read SCR via ACMD51 and switch to 4-bit bus via ACMD6 if supported.
 *
 * @param rca      Relative card address from CMD3.
 * @param sd_spec  Optional output for SCR SD_SPEC version field.
 * @retval SD_OK on success, error code otherwise.
 */
static SD_Error sdio_enable_wide_bus(uint32_t rca, uint8_t *sd_spec)
{
    SD_Error err;
    uint32_t scr[2] = {0, 0};
    uint32_t index = 0;
    uint32_t tick_start;
    uint32_t spin = 0U;

    sdio_send_cmd(SD_CMD_SET_BLOCKLEN, SDIO_CMD_WAITRESP_SHORT, 8);
    err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
    if (err != SD_OK)
        return err;

    sdio_send_cmd(SD_CMD_APP_CMD, SDIO_CMD_WAITRESP_SHORT, rca);
    err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
    if (err != SD_OK)
        return err;

    SDIO->DTIMER = SDIO_DATATIMEOUT;
    SDIO->DLEN = 8;
    SDIO->ICR = SDIO_ALL_DATA_FLAGS;
    SDIO->DCTRL =
        SDIO_DCTRL_DTDIR_CARD2CTRL | SDIO_DCTRL_DBLOCKSIZE_VALUE(3) | SDIO_DCTRL_DTMODE_BLOCK |
        SDIO_DCTRL_DTEN;

    sdio_send_cmd(SD_CMD_SD_APP_SEND_SCR, SDIO_CMD_WAITRESP_SHORT, 0);
    err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
    if (err != SD_OK)
    {
        SDIO->DCTRL = 0;
        SDIO->ICR = SDIO_ALL_DATA_FLAGS;
        return err;
    }

    tick_start = rt_tick_get();
    while (1)
    {
        uint32_t sta = SDIO->STA;

        if (sta & (SDIO_STA_DCRCFAIL | SDIO_STA_DTIMEOUT | SDIO_STA_RXOVERR | SDIO_STA_STBITERR))
        {
            SDIO->DCTRL = 0;
            SDIO->ICR = SDIO_ALL_DATA_FLAGS;
            if (sta & SDIO_STA_RXOVERR)
                return SD_RX_OVERRUN;
            if (sta & SDIO_STA_DTIMEOUT)
                return SD_DATA_TIMEOUT;
            return SD_DATA_CRC_FAIL;
        }
        if (sta & SDIO_STA_RXDAVL)
        {
            scr[index++] = SDIO->FIFO;
            if (index >= 2)
                break;
            continue;
        }
        if (rt_tick_get() - tick_start >= rt_tick_from_millisecond(SDIO_CMD_TIMEOUT_MS))
        {
            SDIO->DCTRL = 0;
            SDIO->ICR = SDIO_ALL_DATA_FLAGS;
            return SD_DATA_TIMEOUT;
        }
        if (spin < 4096U)
            spin++;
        else
            rt_thread_mdelay(1);
    }

    tick_start = rt_tick_get();
    while ((SDIO->STA & SDIO_STA_RXACT) && !(SDIO->STA & SDIO_STA_DATAEND))
    {
        if (rt_tick_get() - tick_start >= rt_tick_from_millisecond(SDIO_CMD_TIMEOUT_MS))
            break;
    }

    SDIO->DCTRL = 0;
    SDIO->ICR = SDIO_ALL_DATA_FLAGS;

    {
        uint32_t scr_high = sdio_bswap32(scr[0]);
        uint32_t scr_low = sdio_bswap32(scr[1]);

        scr[0] = scr_low;
        scr[1] = scr_high;
    }

    if (sd_spec != RT_NULL)
        *sd_spec = (uint8_t)((scr[1] >> 24) & 0x0FU);

    /* The SCR read above set the card block length to 8; restore 512 so SDSC
     * cards accept later CMD17/18/24/25 (SDHC cards ignore CMD16). */
    sdio_send_cmd(SD_CMD_SET_BLOCKLEN, SDIO_CMD_WAITRESP_SHORT, 512);
    err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
    if (err != SD_OK)
        return err;

    if (!(scr[1] & SD_WIDE_BUS_SUPPORT))
        return SD_OK;

    err = sdio_send_app_cmd(rca, SD_CMD_APP_SD_SET_BUSWIDTH, 2, SDIO_CMD_TIMEOUT_MS);
    if (err != SD_OK)
        return err;

    {
        uint32_t clkcr = SDIO->CLKCR & ~(SDIO_CLKCR_CLKEN | SDIO_CLKCR_WIDBUS_MASK);

        SDIO->CLKCR = clkcr;
        rt_hw_us_delay(5);
        SDIO->CLKCR = clkcr | SDIO_CLKCR_WIDBUS_4b | SDIO_CLKCR_CLKEN;
        rt_hw_us_delay(10);
    }

    return SD_OK;
}

static SD_Error sdio_cmd6_read_status(uint32_t arg, uint8_t status[64])
{
    SD_Error err;
    uint32_t *words = (uint32_t *)status;
    uint32_t index = 0U;
    uint32_t tick_start;
    uint32_t spin = 0U;

    SDIO->DTIMER = SDIO_DATATIMEOUT;
    SDIO->DLEN = 64U;
    SDIO->ICR = SDIO_ALL_DATA_FLAGS;
    SDIO->DCTRL = SDIO_DCTRL_DTDIR_CARD2CTRL | SDIO_DCTRL_DBLOCKSIZE_VALUE(6) |
                  SDIO_DCTRL_DTMODE_BLOCK | SDIO_DCTRL_DTEN;

    sdio_send_cmd(SD_CMD_HS_SWITCH, SDIO_CMD_WAITRESP_SHORT, arg);
    err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
    if (err != SD_OK)
    {
        SDIO->DCTRL = 0;
        SDIO->ICR = SDIO_ALL_DATA_FLAGS;
        return err;
    }

    tick_start = rt_tick_get();
    while (1)
    {
        uint32_t sta = SDIO->STA;

        if (sta & (SDIO_STA_DCRCFAIL | SDIO_STA_DTIMEOUT | SDIO_STA_RXOVERR | SDIO_STA_STBITERR))
        {
            SDIO->DCTRL = 0;
            SDIO->ICR = SDIO_ALL_DATA_FLAGS;
            if (sta & SDIO_STA_RXOVERR)
                return SD_RX_OVERRUN;
            if (sta & SDIO_STA_DTIMEOUT)
                return SD_DATA_TIMEOUT;
            return SD_DATA_CRC_FAIL;
        }
        if (sta & SDIO_STA_RXDAVL)
        {
            words[index++] = SDIO->FIFO;
            if (index >= 16U)
                break;
            continue;
        }
        if (rt_tick_get() - tick_start >= rt_tick_from_millisecond(SDIO_CMD_TIMEOUT_MS))
        {
            SDIO->DCTRL = 0;
            SDIO->ICR = SDIO_ALL_DATA_FLAGS;
            return SD_DATA_TIMEOUT;
        }
        if (spin < 4096U)
            spin++;
        else
            rt_thread_mdelay(1);
    }

    tick_start = rt_tick_get();
    while ((SDIO->STA & SDIO_STA_RXACT) && !(SDIO->STA & SDIO_STA_DATAEND))
    {
        if (rt_tick_get() - tick_start >= rt_tick_from_millisecond(SDIO_CMD_TIMEOUT_MS))
            break;
    }

    SDIO->DCTRL = 0;
    SDIO->ICR = SDIO_ALL_DATA_FLAGS;
    return SD_OK;
}

static rt_bool_t sdio_switch_high_speed(void)
{
    uint32_t status_words[16];
    uint8_t *status = (uint8_t *)status_words;

    if (sdio_cmd6_read_status(0x00FFFFF1U, status) != SD_OK)
        return RT_FALSE;

    if ((status[13] & 0x02U) == 0U)
        return RT_FALSE;

    if (sdio_cmd6_read_status(0x80FFFFF1U, status) != SD_OK)
        return RT_FALSE;

    if ((status[16] & 0x0FU) != 1U)
        return RT_FALSE;

    rt_thread_mdelay(1);
    return RT_TRUE;
}

/**
 * @brief Full SD card initialisation sequence (CMD0 -> CMD8 -> ACMD41 -> CMD2 -> CMD3 ->
 *        CMD7 -> CMD9 -> CMD16).
 *
 * Detects card type (SDSC/SDHC), parses CSD for capacity, sets block length to 512,
 * switches to high-speed clock, probes CMD6 HS mode, and enables 4-bit wide bus.
 *
 * @retval SD_OK on success, error code otherwise.
 */
static SD_Error sdio_sdcard_config(void)
{
    SD_Error err;
    uint32_t resp;
    rt_bool_t sd_hcs = RT_FALSE;
    uint32_t rca = 0;
    uint32_t csd[4];
    uint8_t sd_spec = 0;

    /* CMD0 - GO_IDLE_STATE (send 3 times after hotplug settle so card enters IDLE reliably) */
    err = SD_ERROR;
    for (int i = 0; i < 3; i++)
    {
        SD_Error cmd0_err;

        sdio_send_cmd(SD_CMD_GO_IDLE_STATE, SDIO_CMD_WAITRESP_NO, 0);
        cmd0_err = sdio_cmd_sent_wait(SDIO_CMD_TIMEOUT_MS);
        if (cmd0_err == SD_OK)
            err = SD_OK;
        rt_thread_mdelay(2);
    }
    if (err != SD_OK)
    {
        SD_LOG("SDIO err step=CMD0 err=%d STA=%08lx\n", (int)err, (unsigned long)SDIO->STA);
        return err;
    }

    /* CMD8 - SEND_IF_COND (retry up to 3 times on timeout) */
    for (int i = 0; i < 3; i++)
    {
        sdio_send_cmd(SD_CMD_HS_SEND_EXT_CSD, SDIO_CMD_WAITRESP_SHORT, SD_CHECK_PATTERN);
        err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
        if (err == SD_OK)
        {
            resp = SDIO->RESP1;
            if ((resp & 0xFFU) != 0xAAU)
            {
                SD_LOG("SDIO err step=CMD8 err=%d STA=%08lx\n",
                       (int)SD_INVALID_VOLTRANGE,
                       (unsigned long)SDIO->STA);
                return SD_INVALID_VOLTRANGE;
            }
            sd_hcs = RT_TRUE;
            break;
        }
        rt_thread_mdelay(2);
    }

    /* ACMD41 loop */
    {
        uint32_t init_timeout_ticks = rt_tick_from_millisecond(SDIO_INIT_TIMEOUT_MS);
        uint32_t init_start_tick = rt_tick_get();

        do
        {
            uint32_t ocr_arg = SD_OCR_VOLTAGE_MASK | (sd_hcs ? SD_OCR_HCS : 0);

            if (!usb_sdio_card_inserted())
                return SD_ERROR;

            sdio_send_cmd(SD_CMD_APP_CMD, SDIO_CMD_WAITRESP_SHORT, 0);
            err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
            if (err != SD_OK)
            {
                if ((rt_tick_get() - init_start_tick) >= init_timeout_ticks)
                {
                    SD_LOG("SDIO err step=CMD55 err=%d STA=%08lx\n",
                           (int)err,
                           (unsigned long)SDIO->STA);
                    return err;
                }
                rt_thread_mdelay(10);
                continue;
            }

            sdio_send_cmd(SD_CMD_APP_SD_SEND_OP_COND, SDIO_CMD_WAITRESP_SHORT, ocr_arg);
            err = sdio_cmd_resp_wait_no_crc(SDIO_CMD_TIMEOUT_MS);
            if (err == SD_OK)
            {
                resp = SDIO->RESP1;
                if (resp & SD_OCR_POWER_UP_BUSY)
                {
                    sd_hcs = (resp & SD_OCR_CCS) ? RT_TRUE : RT_FALSE;
                    break;
                }
            }
            if ((rt_tick_get() - init_start_tick) >= init_timeout_ticks)
            {
                if (sd_hcs)
                {
                    sd_hcs = RT_FALSE;
                    init_start_tick = rt_tick_get();
                    continue;
                }
                SD_LOG("SDIO err step=ACMD41 err=%d STA=%08lx\n",
                       (int)SD_CMD_RSP_TIMEOUT,
                       (unsigned long)SDIO->STA);
                return SD_CMD_RSP_TIMEOUT;
            }
            rt_thread_mdelay(10);
        } while (1);
    }

    /* CMD2 - ALL_SEND_CID */
    sdio_send_cmd(SD_CMD_ALL_SEND_CID, SDIO_CMD_WAITRESP_LONG, 0);
    err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
    if (err != SD_OK)
    {
        SD_LOG("SDIO err step=CMD2 err=%d STA=%08lx\n", (int)err, (unsigned long)SDIO->STA);
        return err;
    }

    /* CMD3 - SET_REL_ADDR */
    sdio_send_cmd(SD_CMD_SET_REL_ADDR, SDIO_CMD_WAITRESP_SHORT, 0);
    err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
    if (err != SD_OK)
    {
        SD_LOG("SDIO err step=CMD3 err=%d STA=%08lx\n", (int)err, (unsigned long)SDIO->STA);
        return err;
    }

    rca = SDIO->RESP1 & 0xFFFF0000;
    if (rca == 0)
    {
        SD_LOG("SDIO err step=RCA err=%d STA=%08lx\n",
                   (int)SD_ERROR,
                   (unsigned long)SDIO->STA);
        return SD_ERROR;
    }
    s_sdio_rca = rca;

    /* CMD9 - SEND_CSD (must be in Stand-by state, before CMD7 SELECT) */
    sdio_send_cmd(SD_CMD_SEND_CSD, SDIO_CMD_WAITRESP_LONG, rca);
    err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
    if (err != SD_OK)
    {
        SD_LOG("SDIO err step=CMD9 err=%d STA=%08lx\n", (int)err, (unsigned long)SDIO->STA);
        return err;
    }

    csd[0] = SDIO->RESP1;
    csd[1] = SDIO->RESP2;
    csd[2] = SDIO->RESP3;
    csd[3] = SDIO->RESP4;

    /* CMD7 - SELECT */
    sdio_send_cmd(SD_CMD_SEL_DESEL_CARD, SDIO_CMD_WAITRESP_SHORT, rca);
    err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
    if (err != SD_OK)
    {
        SD_LOG("SDIO err step=CMD7 err=%d STA=%08lx\n", (int)err, (unsigned long)SDIO->STA);
        return err;
    }

    g_sd_cardinfo.CardBlockSize = 512;

    uint8_t csd_ver = (uint8_t) sdio_get_resp_bits(csd, 127, 2);
    if (csd_ver == 0)
    {
        uint32_t read_bl_len = sdio_get_resp_bits(csd, 83, 4);
        uint32_t c_size = sdio_get_resp_bits(csd, 73, 12);
        uint32_t c_size_mult = sdio_get_resp_bits(csd, 49, 3);
        uint64_t block_count = ((uint64_t) c_size + 1U) << (c_size_mult + 2U);

        g_sd_cardinfo.CardCapacity = (uint32_t) ((block_count * (1ULL << read_bl_len)) / 512U);
        g_sd_cardinfo.CardType = 0;
    }
    else if (csd_ver == 1)
    {
        uint32_t c_size = sdio_get_resp_bits(csd, 69, 22);

        g_sd_cardinfo.CardCapacity = (c_size + 1) * 1024;
        g_sd_cardinfo.CardType = 1;
    }
    else
    {
        SD_LOG("SDIO err step=CSD err=%d STA=%08lx\n",
                   (int)SD_UNSUPPORTED_FEATURE,
                   (unsigned long)SDIO->STA);
        return SD_UNSUPPORTED_FEATURE;
    }

    /* CMD16 - SET_BLOCKLEN = 512 */
    sdio_send_cmd(SD_CMD_SET_BLOCKLEN, SDIO_CMD_WAITRESP_SHORT, 512);
    err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
    if (err != SD_OK)
    {
        SD_LOG("SDIO err step=CMD16 err=%d STA=%08lx\n", (int)err, (unsigned long)SDIO->STA);
        return err;
    }

    /* Enable 4-bit wide bus, probe High-Speed mode (CMD6), and tune SDIO clock. */
    err = sdio_enable_wide_bus(rca, &sd_spec);
    if (err != SD_OK)
    {
        SD_LOG("SDIO err step=BUS4 err=%d STA=%08lx\n", (int)err, (unsigned long)SDIO->STA);
        return err;
    }

    s_sd_high_speed = 0U;
    if ((sd_spec >= 1U) && sdio_switch_high_speed())
    {
        s_sd_high_speed = 1U;
    }

    {
        uint32_t clkcr = (SDIO->CLKCR & ~SDIO_CLKCR_NEGEDGE_MASK) |
                         SDIO_CLKCR_NEGEDGE_RISE | SDIO_CLKCR_HWFC_EN;
        SDIO->CLKCR = clkcr;
        rt_hw_us_delay(10);
    }

    {
        static const uint32_t hs_freqs[] = {36000000U, 24000000U, 18000000U};
        static const uint32_t sd_freqs[] = {24000000U, 18000000U, 12000000U};
        const uint32_t *freqs = s_sd_high_speed ? hs_freqs : sd_freqs;
        uint32_t chosen_freq = s_sd_high_speed ? 18000000U : 12000000U;
        uint32_t probe_blocks = 2U;
        uint8_t *probe_buf = (uint8_t *)rt_malloc(SDIO_BLOCKSIZE * 2U);

        if (probe_buf == RT_NULL)
        {
            probe_blocks = 1U;
            probe_buf = (uint8_t *)rt_malloc(SDIO_BLOCKSIZE);
        }

        if (probe_buf != RT_NULL)
        {
            s_probing_clk = 1U;
            for (uint32_t i = 0U; i < 3U; i++)
            {
                rt_bool_t ok = RT_TRUE;

                sdio_set_clock(freqs[i]);
                rt_thread_mdelay(2);
                for (uint32_t round = 0U; round < 4U; round++)
                {
                    if (sdio_read_blocks_unlocked(probe_buf, 0U, probe_blocks) != SD_OK)
                    {
                        ok = RT_FALSE;
                        break;
                    }
                }
                if (ok)
                {
                    chosen_freq = freqs[i];
                    break;
                }
            }
            s_probing_clk = 0U;
            rt_free(probe_buf);
        }
        else
        {
            chosen_freq = s_sd_high_speed ? 24000000U : 18000000U;
        }
        sdio_set_clock(chosen_freq);
        s_sdio_cur_freq = chosen_freq;
    }
    rt_thread_mdelay(5);

    return SD_OK;
}

/**
 * @brief Initialise SDIO peripheral and configure the SD card.
 */
void sdio_init(void)
{
    sdio_mutex_ensure_init();

    rt_mutex_take(&s_sdio_mutex, RT_WAITING_FOREVER);

    s_card_write_busy = 0U;
    s_sdio_rca = 0U;
    s_sd_high_speed = 0U;
    s_sdio_cur_freq = 0U;
    g_sd_cardinfo.CardCapacity = 0U;
    sdio_set_card_ready(0);

    sdio_gpio_init();
    sdio_trans_init();

    sdio_param_deinit();
    rt_thread_mdelay(2);

    NVIC_ClearPendingIRQ(SDIO_IRQ_VECTOR);
    NVIC_SetPriority(SDIO_IRQ_VECTOR, 9);
    NVIC_EnableIRQ(SDIO_IRQ_VECTOR);
    NVIC_ClearPendingIRQ(SDIO_DMA_IRQ_VECTOR);
    NVIC_SetPriority(SDIO_DMA_IRQ_VECTOR, 9);
    NVIC_EnableIRQ(SDIO_DMA_IRQ_VECTOR);

    sdio_param_init();

    if (sdio_sdcard_config() == SD_OK)
    {
        sdio_set_card_ready(1);
        SD_LOG("SDIO init success: type=%u hs=%u blk=%lu clkcr=%08lx rca=%08lx sta=%08lx\n",
                   (unsigned int)g_sd_cardinfo.CardType,
                   (unsigned int)s_sd_high_speed,
                   (unsigned long)g_sd_cardinfo.CardCapacity,
                   (unsigned long)SDIO->CLKCR,
                   (unsigned long)s_sdio_rca,
                   (unsigned long)SDIO->STA);
    }

    rt_mutex_release(&s_sdio_mutex);
}

/**
 * @brief De-initialise SDIO peripheral, disable interrupts, reset registers.
 */
void sdio_deinit(void)
{
    rt_mutex_take(&s_sdio_mutex, RT_WAITING_FOREVER);

    sdio_stream_abort_unlocked();
    if (s_card_write_busy && sdio_is_card_ready() && usb_sdio_card_inserted())
        (void)sdio_wait_card_ready();
    s_card_write_busy = 0U;
    s_sdio_cur_freq = 0U;
    sdio_set_card_ready(0);
    g_sd_cardinfo.CardCapacity = 0U;
    NVIC_DisableIRQ(SDIO_DMA_IRQ_VECTOR);
    NVIC_DisableIRQ(SDIO_IRQ_VECTOR);
    SDIO_DMA_CHANNEL->CFGR &= ~DMA_CFGR1_EN;
    DMA2->INTFCR = DMA_CGIF4;
    SDIO->MASK = 0;
    sdio_param_deinit();
    sdio_gpio_deinit();

    rt_mutex_release(&s_sdio_mutex);
}

/**
 * @brief Retrieve card info (filled during sdio_sdcard_config, no-op here).
 */
void sdio_get_card_info(void)
{
    /* filled during sdio_sdcard_config() */
}

/**
 * @brief Read blocks from SD card using DMA with SDIO interrupt completion.
 *        Caller must hold s_sdio_mutex (see sdio_read_blocks).
 *
 * @param buf          Destination buffer (4-byte aligned).
 * @param start_block  Starting block number.
 * @param nblocks      Number of 512-byte blocks to read.
 * @retval SD_OK on success, error code otherwise.
 */
static SD_Error sdio_read_blocks_unlocked(uint8_t *buf, uint32_t start_block, uint32_t nblocks)
{
    SD_Error err;
    SD_Error wait_err;
    uint32_t total_bytes;
    uint32_t dma_count;
    uint32_t addr;
    rt_bool_t dma_timeout = RT_FALSE;

    if (!sdio_is_card_ready() && !s_probing_clk)
        return SD_NOT_CONFIGURED;
    if (nblocks == 0)
        return SD_OK;

    if (!s_probing_clk)
        sdio_stream_abort_unlocked();

    if (s_card_write_busy)
    {
        err = sdio_wait_card_ready();
        s_card_write_busy = 0U;
        if (err != SD_OK)
            return err;
    }

    total_bytes = nblocks * SDIO_BLOCKSIZE;
    addr = (g_sd_cardinfo.CardType == 1) ? start_block : (start_block * SDIO_BLOCKSIZE);

    SDIO->MASK = 0;
    SDIO->DCTRL = 0;
    SDIO->ICR = SDIO_ALL_DATA_FLAGS | SDIO_STATIC_CMD_FLAGS;
    DMA2->INTFCR = DMA_CGIF4;

    SDIO->DTIMER = SDIO_DATATIMEOUT;
    SDIO->DLEN = total_bytes;

    SDIO->DCTRL = SDIO_DCTRL_DTDIR_CARD2CTRL | SDIO_DCTRL_DMAEN |
                  SDIO_DCTRL_DBLOCKSIZE_VALUE(SDIO_BLOCK_SIZE_VALUE) | SDIO_DCTRL_DTMODE_BLOCK;

    dma_count = total_bytes / 4U;
    SDIO_DMA_CHANNEL->CFGR = DMA_CFGR1_MINC | DMA_CFGR1_MSIZE_1 | DMA_CFGR1_PSIZE_1 | DMA_CFGR1_PL;
    SDIO_DMA_CHANNEL->CNTR = (uint16_t)dma_count;
    SDIO_DMA_CHANNEL->PADDR = SDIO_FIFO_ADDRESS;
    SDIO_DMA_CHANNEL->MADDR = (uint32_t)buf;

    SDIO->ICR = SDIO_ALL_DATA_FLAGS;
    rt_completion_init(&s_sdio_comp);
    s_transfer_err = SD_OK;
    SDIO->MASK = SDIO_STA_DATAEND | SDIO_STA_DCRCFAIL | SDIO_STA_DTIMEOUT | SDIO_STA_RXOVERR |
                 SDIO_STA_STBITERR;
    SDIO_DMA_CHANNEL->CFGR |= DMA_CFGR1_EN;
    SDIO->DCTRL |= SDIO_DCTRL_DTEN;

    if (nblocks > 1)
        sdio_send_cmd(SD_CMD_READ_MULT_BLOCK, SDIO_CMD_WAITRESP_SHORT, addr);
    else
        sdio_send_cmd(SD_CMD_READ_SINGLE_BLOCK, SDIO_CMD_WAITRESP_SHORT, addr);

    err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
    if (err != SD_OK)
    {
        SDIO_DMA_CHANNEL->CFGR &= ~DMA_CFGR1_EN;
        SDIO->DCTRL = 0;
        SDIO->MASK = 0;
        SDIO->ICR = SDIO_ALL_DATA_FLAGS;
        if (!s_probing_clk)
        {
            SD_LOG("RD cmd fail: lba=%lu n=%lu err=%d STA=%08lx DCOUNT=%lu DMA=%lu\n",
                   (unsigned long)start_block,
                   (unsigned long)nblocks,
                   (int)err,
                   (unsigned long)SDIO->STA,
                   (unsigned long)SDIO->DCOUNT,
                   (unsigned long)SDIO_DMA_CHANNEL->CNTR);
        }
        return err;
    }

    wait_err = sdio_wait_completion(SDIO_TRANS_TIMEOUT_MS);

    if ((wait_err == SD_OK) && (s_transfer_err == SD_OK))
    {
        uint32_t dma_tick = rt_tick_get();
        uint32_t dma_wait_ticks = rt_tick_from_millisecond(10);

        while (SDIO_DMA_CHANNEL->CNTR != 0)
        {
            if (rt_tick_get() - dma_tick >= dma_wait_ticks)
            {
                dma_timeout = RT_TRUE;
                break;
            }
        }
    }

    SDIO_DMA_CHANNEL->CFGR &= ~DMA_CFGR1_EN;
    SDIO->DCTRL = 0;
    SDIO->MASK = 0;

    if (wait_err == SD_NOT_CONFIGURED)
    {
        SDIO->ICR = SDIO_ALL_DATA_FLAGS;
        return SD_NOT_CONFIGURED;
    }

    if ((wait_err != SD_OK) || dma_timeout)
    {
        if (!s_probing_clk)
        {
            SD_LOG("RD fail: lba=%lu n=%lu err=%d STA=%08lx DCOUNT=%lu DMA=%lu\n",
                   (unsigned long)start_block,
                   (unsigned long)nblocks,
                   (int)SD_DATA_TIMEOUT,
                   (unsigned long)SDIO->STA,
                   (unsigned long)SDIO->DCOUNT,
                   (unsigned long)SDIO_DMA_CHANNEL->CNTR);
        }
        SDIO->ICR = SDIO_ALL_DATA_FLAGS;
        if (nblocks > 1)
        {
            sdio_send_cmd(SD_CMD_STOP_TRANSMISSION, SDIO_CMD_WAITRESP_SHORT, 0);
            (void)sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
        }
        return SD_DATA_TIMEOUT;
    }
    if (s_transfer_err != SD_OK)
    {
        if (!s_probing_clk)
        {
            SD_LOG("RD fail: lba=%lu n=%lu err=%d STA=%08lx DCOUNT=%lu DMA=%lu\n",
                   (unsigned long)start_block,
                   (unsigned long)nblocks,
                   (int)s_transfer_err,
                   (unsigned long)SDIO->STA,
                   (unsigned long)SDIO->DCOUNT,
                   (unsigned long)SDIO_DMA_CHANNEL->CNTR);
        }
        SDIO->ICR = SDIO_ALL_DATA_FLAGS;
        if (nblocks > 1)
        {
            sdio_send_cmd(SD_CMD_STOP_TRANSMISSION, SDIO_CMD_WAITRESP_SHORT, 0);
            (void)sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
        }
        return s_transfer_err;
    }

    SDIO->ICR = SDIO_ALL_DATA_FLAGS;

    if (nblocks > 1)
    {
        sdio_send_cmd(SD_CMD_STOP_TRANSMISSION, SDIO_CMD_WAITRESP_SHORT, 0);
        err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
        if (err != SD_OK)
            return err;
    }

    return SD_OK;
}

/**
 * @brief Read blocks from SD card (thread-safe wrapper taking s_sdio_mutex).
 */
SD_Error sdio_read_blocks(uint8_t *buf, uint32_t start_block, uint32_t nblocks)
{
    SD_Error err;

    rt_mutex_take(&s_sdio_mutex, RT_WAITING_FOREVER);
    err = sdio_read_blocks_unlocked(buf, start_block, nblocks);
    rt_mutex_release(&s_sdio_mutex);

    return err;
}

/**
 * @brief Write blocks to SD card using DMA with SDIO interrupt completion.
 *        Caller must hold s_sdio_mutex (see sdio_write_blocks).
 *
 * @param buf          Source buffer (4-byte aligned).
 * @param start_block  Starting block number.
 * @param nblocks      Number of 512-byte blocks to write.
 * @retval SD_OK on success, error code otherwise.
 */
static SD_Error sdio_write_blocks_unlocked(uint8_t *buf, uint32_t start_block, uint32_t nblocks)
{
    SD_Error err;
    SD_Error wait_err;
    uint32_t total_bytes;
    uint32_t addr;

    if (!sdio_is_card_ready())
        return SD_NOT_CONFIGURED;
    if (nblocks == 0)
        return SD_OK;

    sdio_stream_abort_unlocked();

    if (s_card_write_busy)
    {
        err = sdio_wait_card_ready();
        s_card_write_busy = 0U;
        if (err != SD_OK)
            return err;
    }

    total_bytes = nblocks * SDIO_BLOCKSIZE;

    SDIO->MASK = 0;
    SDIO->DCTRL = 0;
    SDIO->ICR = SDIO_ALL_DATA_FLAGS | SDIO_STATIC_CMD_FLAGS;

    addr = (g_sd_cardinfo.CardType == 1) ? start_block : (start_block * SDIO_BLOCKSIZE);

    if (nblocks > 1)
    {
        (void)sdio_send_app_cmd(s_sdio_rca, SD_CMD_SET_BLOCK_COUNT, nblocks, SDIO_CMD_TIMEOUT_MS);
        sdio_send_cmd(SD_CMD_WRITE_MULT_BLOCK, SDIO_CMD_WAITRESP_SHORT, addr);
    }
    else
    {
        sdio_send_cmd(SD_CMD_WRITE_SINGLE_BLOCK, SDIO_CMD_WAITRESP_SHORT, addr);
    }

    err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
    if (err != SD_OK)
    {
        SDIO->DCTRL = 0;
        SD_LOG("WR cmd fail: lba=%lu n=%lu err=%d STA=%08lx\n",
               (unsigned long)start_block,
               (unsigned long)nblocks,
               (int)err,
               (unsigned long)SDIO->STA);
        return err;
    }

    SDIO->ICR = SDIO_ALL_DATA_FLAGS;
    DMA2->INTFCR = DMA_CGIF4;
    rt_completion_init(&s_sdio_comp);
    s_transfer_err = SD_OK;
    SDIO->MASK = SDIO_STA_DATAEND | SDIO_STA_DCRCFAIL | SDIO_STA_DTIMEOUT | SDIO_STA_TXUNDERR |
                 SDIO_STA_STBITERR;

    SDIO_DMA_CHANNEL->CFGR =
        DMA_CFGR1_DIR | DMA_CFGR1_MINC | DMA_CFGR1_MSIZE_1 | DMA_CFGR1_PSIZE_1 | DMA_CFGR1_PL;
    SDIO_DMA_CHANNEL->CNTR = (uint16_t)(total_bytes / 4U);
    SDIO_DMA_CHANNEL->PADDR = SDIO_FIFO_ADDRESS;
    SDIO_DMA_CHANNEL->MADDR = (uint32_t)buf;
    SDIO_DMA_CHANNEL->CFGR |= DMA_CFGR1_EN;

    SDIO->DTIMER = SDIO_DATATIMEOUT;
    SDIO->DLEN = total_bytes;
    SDIO->DCTRL = SDIO_DCTRL_DTDIR_CTRL2CARD | SDIO_DCTRL_DMAEN |
                  SDIO_DCTRL_DBLOCKSIZE_VALUE(SDIO_BLOCK_SIZE_VALUE) | SDIO_DCTRL_DTMODE_BLOCK |
                  SDIO_DCTRL_DTEN;

    wait_err = sdio_wait_completion(SDIO_TRANS_TIMEOUT_MS);

    SDIO_DMA_CHANNEL->CFGR &= ~DMA_CFGR1_EN;
    SDIO->DCTRL = 0;
    SDIO->MASK = 0;

    if (wait_err == SD_NOT_CONFIGURED)
    {
        SDIO->ICR = SDIO_ALL_DATA_FLAGS;
        return SD_NOT_CONFIGURED;
    }

    if (wait_err != SD_OK)
    {
        SD_LOG("WR fail: lba=%lu n=%lu err=%d STA=%08lx DCOUNT=%lu DMA=%lu\n",
               (unsigned long)start_block,
               (unsigned long)nblocks,
               (int)SD_DATA_TIMEOUT,
               (unsigned long)SDIO->STA,
               (unsigned long)SDIO->DCOUNT,
               (unsigned long)SDIO_DMA_CHANNEL->CNTR);
        SDIO->ICR = SDIO_ALL_DATA_FLAGS;
        if (nblocks > 1)
        {
            sdio_send_cmd(SD_CMD_STOP_TRANSMISSION, SDIO_CMD_WAITRESP_SHORT, 0);
            (void)sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
            s_card_write_busy = 1U;
        }
        return SD_DATA_TIMEOUT;
    }
    if (s_transfer_err != SD_OK)
    {
        SD_LOG("WR fail: lba=%lu n=%lu err=%d STA=%08lx DCOUNT=%lu DMA=%lu\n",
               (unsigned long)start_block,
               (unsigned long)nblocks,
               (int)s_transfer_err,
               (unsigned long)SDIO->STA,
               (unsigned long)SDIO->DCOUNT,
               (unsigned long)SDIO_DMA_CHANNEL->CNTR);
        SDIO->ICR = SDIO_ALL_DATA_FLAGS;
        if (nblocks > 1)
        {
            sdio_send_cmd(SD_CMD_STOP_TRANSMISSION, SDIO_CMD_WAITRESP_SHORT, 0);
            (void)sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
            s_card_write_busy = 1U;
        }
        return s_transfer_err;
    }

    SDIO->ICR = SDIO_ALL_DATA_FLAGS;

    if (nblocks > 1)
    {
        sdio_send_cmd(SD_CMD_STOP_TRANSMISSION, SDIO_CMD_WAITRESP_SHORT, 0);
        err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
        s_card_write_busy = 1U;
        return err;
    }

    s_card_write_busy = 1U;
    return SD_OK;
}

/**
 * @brief Write blocks to SD card (thread-safe wrapper taking s_sdio_mutex).
 */
SD_Error sdio_write_blocks(uint8_t *buf, uint32_t start_block, uint32_t nblocks)
{
    SD_Error err;

    rt_mutex_take(&s_sdio_mutex, RT_WAITING_FOREVER);
    err = sdio_write_blocks_unlocked(buf, start_block, nblocks);
    rt_mutex_release(&s_sdio_mutex);

    return err;
}

/**
 * @brief Abort any active multi-block SDIO stream and stop card transmission.
 */
static void sdio_stream_abort_unlocked(void)
{
    sdio_stream_dir_t dir = s_stream_dir;

    if (dir == SDIO_STREAM_NONE)
        return;

    SDIO_DMA_CHANNEL->CFGR &= ~(DMA_CFGR1_EN | DMA_CFGR1_TCIE | DMA_CFGR1_TEIE);
    DMA2->INTFCR = DMA_CGIF4;
    SDIO->MASK = 0;
    SDIO->DCTRL = 0;
    SDIO->ICR = SDIO_ALL_DATA_FLAGS | SDIO_STATIC_CMD_FLAGS;
    s_stream_dir = SDIO_STREAM_NONE;
    s_stream_next_lba = 0U;

    if (sdio_is_card_ready() && usb_sdio_card_inserted())
    {
        sdio_send_cmd(SD_CMD_STOP_TRANSMISSION, SDIO_CMD_WAITRESP_SHORT, 0);
        (void)sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
        if (dir == SDIO_STREAM_WRITE)
            s_card_write_busy = 1U;
    }
}

/**
 * @brief Recover SD card from lingering data/rcv/prg state after a failed chunk.
 *
 * @retval SD_OK if card returned to TRAN READY_FOR_DATA, SD_NOT_CONFIGURED if removed.
 */
static SD_Error sdio_recover_card_state_unlocked(void)
{
    SD_Error err;
    uint32_t tick_start = rt_tick_get();
    uint32_t busy_timeout = rt_tick_from_millisecond(SDIO_TRANS_TIMEOUT_MS);

    sdio_stream_abort_unlocked();
    if (!usb_sdio_card_inserted())
        return SD_NOT_CONFIGURED;

    while ((PERIPHERAL_GPIO_SDIO_D0_IDX->INDR & (1U << PERIPHERAL_GPIO_SDIO_D0_BIT)) == 0U)
    {
        if (!usb_sdio_card_inserted())
            return SD_NOT_CONFIGURED;
        if ((rt_tick_get() - tick_start) >= busy_timeout)
            break;
        rt_thread_mdelay(1);
    }

    sdio_send_cmd(SD_CMD_SEND_STATUS, SDIO_CMD_WAITRESP_SHORT, s_sdio_rca);
    if (sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS) == SD_OK)
    {
        uint32_t state = (SDIO->RESP1 >> 9) & 0x0FU;

        if ((state == 5U) || (state == 6U))
        {
            sdio_send_cmd(SD_CMD_STOP_TRANSMISSION, SDIO_CMD_WAITRESP_SHORT, 0);
            (void)sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
        }
    }

    err = sdio_wait_card_ready();
    if (err == SD_OK)
    {
        sdio_send_cmd(SD_CMD_SEND_STATUS, SDIO_CMD_WAITRESP_SHORT, s_sdio_rca);
        if (sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS) == SD_OK)
        {
            uint32_t state = (SDIO->RESP1 >> 9) & 0x0FU;

            if ((state == 5U) || (state == 6U))
            {
                sdio_send_cmd(SD_CMD_STOP_TRANSMISSION, SDIO_CMD_WAITRESP_SHORT, 0);
                (void)sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
                err = sdio_wait_card_ready();
            }
        }
    }

    s_card_write_busy = 0U;
    return err;
}

/**
 * @brief Return RT_TRUE when an error warrants stepping down SDIO bus frequency.
 */
static rt_bool_t sdio_need_clk_step_down(SD_Error err)
{
    return (err == SD_DATA_CRC_FAIL) || (err == SD_TX_UNDERRUN) || (err == SD_RX_OVERRUN) ||
           (err == SD_START_BIT_ERR) || (err == SD_CMD_CRC_FAIL);
}

/**
 * @brief Retry a failed block read/write up to 3 times with card recovery and clock fallback.
 */
static SD_Error sdio_retry_xfer_unlocked(rt_bool_t is_write, uint8_t *buf, uint32_t sector,
                                         uint32_t nblocks, SD_Error first_err)
{
    SD_Error err = first_err;

    if (!sdio_is_card_ready() || !usb_sdio_card_inserted() || (first_err == SD_NOT_CONFIGURED))
        return first_err;

    for (uint8_t retry = 0U; retry < 3U; retry++)
    {
        SD_Error rec_err;

        if (sdio_need_clk_step_down(err))
            (void)sdio_step_down_clock_unlocked();

        rec_err = sdio_recover_card_state_unlocked();
        if (rec_err == SD_NOT_CONFIGURED)
            return SD_NOT_CONFIGURED;

        SD_LOG("SDIO %s retry %u lba=%lu n=%lu prev_err=%d\n",
               is_write ? "WR" : "RD",
               (unsigned int)(retry + 1U),
               (unsigned long)sector,
               (unsigned long)nblocks,
               (int)err);

        err = is_write ? sdio_write_blocks_unlocked(buf, sector, nblocks)
                       : sdio_read_blocks_unlocked(buf, sector, nblocks);
        if (err == SD_OK)
            return SD_OK;
        if (!sdio_is_card_ready() || !usb_sdio_card_inserted() || (err == SD_NOT_CONFIGURED))
            return SD_NOT_CONFIGURED;
    }

    return err;
}

/**
 * @brief Map latched SDIO data error status bits to an SD_Error code.
 */
static SD_Error sdio_sta_to_err(uint32_t sta)
{
    if (sta & SDIO_STA_DCRCFAIL)
        return SD_DATA_CRC_FAIL;
    if (sta & SDIO_STA_DTIMEOUT)
        return SD_DATA_TIMEOUT;
    if (sta & SDIO_STA_RXOVERR)
        return SD_RX_OVERRUN;
    if (sta & SDIO_STA_TXUNDERR)
        return SD_TX_UNDERRUN;
    if (sta & SDIO_STA_STBITERR)
        return SD_START_BIT_ERR;
    return SD_ERROR;
}

/**
 * @brief Execute one chunk of a continuous CMD18 read stream using HWFC_EN and DMA2 IRQ.
 */
static SD_Error sdio_stream_read_chunk_unlocked(uint8_t *buf, uint32_t start_block,
                                                uint32_t nblocks, uint32_t total_sectors,
                                                bool is_first, bool is_last)
{
    SD_Error err;
    SD_Error wait_err;
    uint32_t chunk_bytes;
    uint32_t dma_cfgr;
    rt_bool_t dma_timeout = RT_FALSE;

    if (!sdio_is_card_ready())
        return SD_NOT_CONFIGURED;
    if (nblocks == 0U)
        return SD_OK;

    if ((is_first && is_last) || (total_sectors > 32768U))
    {
        sdio_stream_abort_unlocked();
        return sdio_read_blocks_unlocked(buf, start_block, nblocks);
    }

    if (!is_first && ((s_stream_dir != SDIO_STREAM_READ) || (start_block != s_stream_next_lba)))
    {
        sdio_stream_abort_unlocked();
        return sdio_read_blocks_unlocked(buf, start_block, nblocks);
    }

    chunk_bytes = nblocks * SDIO_BLOCKSIZE;
    dma_cfgr = DMA_CFGR1_MINC | DMA_CFGR1_MSIZE_1 | DMA_CFGR1_PSIZE_1 | DMA_CFGR1_PL |
               (is_last ? DMA_CFGR1_TEIE : (DMA_CFGR1_TCIE | DMA_CFGR1_TEIE));

    if (is_first)
    {
        uint32_t addr =
            (g_sd_cardinfo.CardType == 1) ? start_block : (start_block * SDIO_BLOCKSIZE);

        sdio_stream_abort_unlocked();
        if (s_card_write_busy)
        {
            err = sdio_wait_card_ready();
            s_card_write_busy = 0U;
            if (err != SD_OK)
                return err;
        }

        SDIO->MASK = 0;
        SDIO->DCTRL = 0;
        SDIO->ICR = SDIO_ALL_DATA_FLAGS | SDIO_STATIC_CMD_FLAGS;
        DMA2->INTFCR = DMA_CGIF4;

        SDIO->DTIMER = SDIO_DATATIMEOUT;
        SDIO->DLEN = total_sectors * SDIO_BLOCKSIZE;
        SDIO->DCTRL = SDIO_DCTRL_DTDIR_CARD2CTRL | SDIO_DCTRL_DMAEN |
                      SDIO_DCTRL_DBLOCKSIZE_VALUE(SDIO_BLOCK_SIZE_VALUE) | SDIO_DCTRL_DTMODE_BLOCK;

        SDIO_DMA_CHANNEL->CFGR = dma_cfgr;
        SDIO_DMA_CHANNEL->CNTR = (uint16_t)(chunk_bytes / 4U);
        SDIO_DMA_CHANNEL->PADDR = SDIO_FIFO_ADDRESS;
        SDIO_DMA_CHANNEL->MADDR = (uint32_t)buf;
        SDIO->ICR = SDIO_ALL_DATA_FLAGS;
        rt_completion_init(&s_sdio_comp);
        s_transfer_err = SD_OK;
        SDIO->MASK = SDIO_STA_DCRCFAIL | SDIO_STA_DTIMEOUT | SDIO_STA_RXOVERR | SDIO_STA_STBITERR;
        SDIO_DMA_CHANNEL->CFGR |= DMA_CFGR1_EN;
        SDIO->DCTRL |= SDIO_DCTRL_DTEN;

        sdio_send_cmd(SD_CMD_READ_MULT_BLOCK, SDIO_CMD_WAITRESP_SHORT, addr);
        err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
        if (err != SD_OK)
        {
            SDIO_DMA_CHANNEL->CFGR &= ~(DMA_CFGR1_EN | DMA_CFGR1_TCIE | DMA_CFGR1_TEIE);
            DMA2->INTFCR = DMA_CGIF4;
            SDIO->DCTRL = 0;
            SDIO->MASK = 0;
            SDIO->ICR = SDIO_ALL_DATA_FLAGS;
            SD_LOG("RD stream cmd fail: lba=%lu tot=%lu err=%d STA=%08lx\n",
                   (unsigned long)start_block,
                   (unsigned long)total_sectors,
                   (int)err,
                   (unsigned long)SDIO->STA);
            return err;
        }
        s_stream_dir = SDIO_STREAM_READ;
    }
    else
    {
        uint32_t sta;

        SDIO->MASK = 0;
        sta = SDIO->STA;
        if ((s_transfer_err != SD_OK) ||
            (sta & (SDIO_STA_DCRCFAIL | SDIO_STA_DTIMEOUT | SDIO_STA_RXOVERR | SDIO_STA_STBITERR)))
        {
            err = (s_transfer_err != SD_OK) ? s_transfer_err : sdio_sta_to_err(sta);
            sdio_stream_abort_unlocked();
            return err;
        }

        rt_completion_init(&s_sdio_comp);
        s_transfer_err = SD_OK;
        DMA2->INTFCR = DMA_CGIF4;
        SDIO_DMA_CHANNEL->CFGR = dma_cfgr;
        SDIO_DMA_CHANNEL->CNTR = (uint16_t)(chunk_bytes / 4U);
        SDIO_DMA_CHANNEL->PADDR = SDIO_FIFO_ADDRESS;
        SDIO_DMA_CHANNEL->MADDR = (uint32_t)buf;
        SDIO->MASK = (is_last ? SDIO_STA_DATAEND : 0U) | SDIO_STA_DCRCFAIL | SDIO_STA_DTIMEOUT |
                     SDIO_STA_RXOVERR | SDIO_STA_STBITERR;
        SDIO_DMA_CHANNEL->CFGR |= DMA_CFGR1_EN;
    }

    wait_err = sdio_wait_completion(SDIO_TRANS_TIMEOUT_MS);

    if ((wait_err == SD_OK) && (s_transfer_err == SD_OK) && is_last)
    {
        uint32_t dma_tick = rt_tick_get();
        uint32_t dma_wait_ticks = rt_tick_from_millisecond(10);

        while (SDIO_DMA_CHANNEL->CNTR != 0)
        {
            if (rt_tick_get() - dma_tick >= dma_wait_ticks)
            {
                dma_timeout = RT_TRUE;
                break;
            }
        }
    }

    SDIO_DMA_CHANNEL->CFGR &= ~(DMA_CFGR1_EN | DMA_CFGR1_TCIE | DMA_CFGR1_TEIE);
    DMA2->INTFCR = DMA_CGIF4;

    if (wait_err == SD_NOT_CONFIGURED)
    {
        SDIO->MASK = 0;
        SDIO->DCTRL = 0;
        SDIO->ICR = SDIO_ALL_DATA_FLAGS;
        s_stream_dir = SDIO_STREAM_NONE;
        s_stream_next_lba = 0U;
        return SD_NOT_CONFIGURED;
    }

    if ((wait_err != SD_OK) || dma_timeout)
    {
        SD_LOG("RD stream fail: lba=%lu n=%lu STA=%08lx DCOUNT=%lu DMA=%lu\n",
               (unsigned long)start_block,
               (unsigned long)nblocks,
               (unsigned long)SDIO->STA,
               (unsigned long)SDIO->DCOUNT,
               (unsigned long)SDIO_DMA_CHANNEL->CNTR);
        sdio_stream_abort_unlocked();
        return SD_DATA_TIMEOUT;
    }
    if (s_transfer_err != SD_OK)
    {
        err = s_transfer_err;
        SD_LOG("RD stream err=%d lba=%lu n=%lu STA=%08lx DCOUNT=%lu\n",
               (int)err,
               (unsigned long)start_block,
               (unsigned long)nblocks,
               (unsigned long)SDIO->STA,
               (unsigned long)SDIO->DCOUNT);
        sdio_stream_abort_unlocked();
        return err;
    }

    if (!is_last)
    {
        s_stream_next_lba = start_block + nblocks;
        return SD_OK;
    }

    SDIO->DCTRL = 0;
    SDIO->MASK = 0;
    SDIO->ICR = SDIO_ALL_DATA_FLAGS;
    s_stream_dir = SDIO_STREAM_NONE;
    s_stream_next_lba = 0U;

    sdio_send_cmd(SD_CMD_STOP_TRANSMISSION, SDIO_CMD_WAITRESP_SHORT, 0);
    return sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
}

/**
 * @brief Execute one chunk of a continuous ACMD23+CMD25 write stream using HWFC_EN and DMA2 IRQ.
 */
static SD_Error sdio_stream_write_chunk_unlocked(uint8_t *buf, uint32_t start_block,
                                                 uint32_t nblocks, uint32_t total_sectors,
                                                 bool is_first, bool is_last)
{
    SD_Error err;
    SD_Error wait_err;
    uint32_t chunk_bytes;
    uint32_t dma_cfgr;

    if (!sdio_is_card_ready())
        return SD_NOT_CONFIGURED;
    if (nblocks == 0U)
        return SD_OK;

    if ((is_first && is_last) || (total_sectors > 32768U))
    {
        sdio_stream_abort_unlocked();
        return sdio_write_blocks_unlocked(buf, start_block, nblocks);
    }

    if (!is_first && ((s_stream_dir != SDIO_STREAM_WRITE) || (start_block != s_stream_next_lba)))
    {
        sdio_stream_abort_unlocked();
        return sdio_write_blocks_unlocked(buf, start_block, nblocks);
    }

    chunk_bytes = nblocks * SDIO_BLOCKSIZE;
    dma_cfgr = DMA_CFGR1_DIR | DMA_CFGR1_MINC | DMA_CFGR1_MSIZE_1 | DMA_CFGR1_PSIZE_1 |
               DMA_CFGR1_PL | (is_last ? DMA_CFGR1_TEIE : (DMA_CFGR1_TCIE | DMA_CFGR1_TEIE));

    if (is_first)
    {
        uint32_t addr =
            (g_sd_cardinfo.CardType == 1) ? start_block : (start_block * SDIO_BLOCKSIZE);

        sdio_stream_abort_unlocked();
        if (s_card_write_busy)
        {
            err = sdio_wait_card_ready();
            s_card_write_busy = 0U;
            if (err != SD_OK)
                return err;
        }

        SDIO->MASK = 0;
        SDIO->DCTRL = 0;
        SDIO->ICR = SDIO_ALL_DATA_FLAGS | SDIO_STATIC_CMD_FLAGS;

        (void)sdio_send_app_cmd(s_sdio_rca,
                                SD_CMD_SET_BLOCK_COUNT,
                                total_sectors,
                                SDIO_CMD_TIMEOUT_MS);
        sdio_send_cmd(SD_CMD_WRITE_MULT_BLOCK, SDIO_CMD_WAITRESP_SHORT, addr);
        err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
        if (err != SD_OK)
        {
            SDIO->DCTRL = 0;
            SD_LOG("WR stream cmd fail: lba=%lu tot=%lu err=%d STA=%08lx\n",
                   (unsigned long)start_block,
                   (unsigned long)total_sectors,
                   (int)err,
                   (unsigned long)SDIO->STA);
            return err;
        }

        SDIO->ICR = SDIO_ALL_DATA_FLAGS;
        DMA2->INTFCR = DMA_CGIF4;
        rt_completion_init(&s_sdio_comp);
        s_transfer_err = SD_OK;
        SDIO->MASK = SDIO_STA_DCRCFAIL | SDIO_STA_DTIMEOUT | SDIO_STA_TXUNDERR | SDIO_STA_STBITERR;
        SDIO_DMA_CHANNEL->CFGR = dma_cfgr;
        SDIO_DMA_CHANNEL->CNTR = (uint16_t)(chunk_bytes / 4U);
        SDIO_DMA_CHANNEL->PADDR = SDIO_FIFO_ADDRESS;
        SDIO_DMA_CHANNEL->MADDR = (uint32_t)buf;
        SDIO_DMA_CHANNEL->CFGR |= DMA_CFGR1_EN;

        SDIO->DTIMER = SDIO_DATATIMEOUT;
        SDIO->DLEN = total_sectors * SDIO_BLOCKSIZE;
        SDIO->DCTRL = SDIO_DCTRL_DTDIR_CTRL2CARD | SDIO_DCTRL_DMAEN |
                      SDIO_DCTRL_DBLOCKSIZE_VALUE(SDIO_BLOCK_SIZE_VALUE) | SDIO_DCTRL_DTMODE_BLOCK |
                      SDIO_DCTRL_DTEN;
        s_stream_dir = SDIO_STREAM_WRITE;
    }
    else
    {
        uint32_t sta;

        SDIO->MASK = 0;
        sta = SDIO->STA;
        if ((s_transfer_err != SD_OK) ||
            (sta & (SDIO_STA_DCRCFAIL | SDIO_STA_DTIMEOUT | SDIO_STA_TXUNDERR | SDIO_STA_STBITERR)))
        {
            err = (s_transfer_err != SD_OK) ? s_transfer_err : sdio_sta_to_err(sta);
            sdio_stream_abort_unlocked();
            return err;
        }

        rt_completion_init(&s_sdio_comp);
        s_transfer_err = SD_OK;
        DMA2->INTFCR = DMA_CGIF4;
        SDIO_DMA_CHANNEL->CFGR = dma_cfgr;
        SDIO_DMA_CHANNEL->CNTR = (uint16_t)(chunk_bytes / 4U);
        SDIO_DMA_CHANNEL->PADDR = SDIO_FIFO_ADDRESS;
        SDIO_DMA_CHANNEL->MADDR = (uint32_t)buf;
        SDIO->MASK = (is_last ? SDIO_STA_DATAEND : 0U) | SDIO_STA_DCRCFAIL | SDIO_STA_DTIMEOUT |
                     SDIO_STA_TXUNDERR | SDIO_STA_STBITERR;
        SDIO_DMA_CHANNEL->CFGR |= DMA_CFGR1_EN;
    }

    wait_err = sdio_wait_completion(SDIO_TRANS_TIMEOUT_MS);

    SDIO_DMA_CHANNEL->CFGR &= ~(DMA_CFGR1_EN | DMA_CFGR1_TCIE | DMA_CFGR1_TEIE);
    DMA2->INTFCR = DMA_CGIF4;

    if (wait_err == SD_NOT_CONFIGURED)
    {
        SDIO->MASK = 0;
        SDIO->DCTRL = 0;
        SDIO->ICR = SDIO_ALL_DATA_FLAGS;
        s_stream_dir = SDIO_STREAM_NONE;
        s_stream_next_lba = 0U;
        return SD_NOT_CONFIGURED;
    }

    if (wait_err != SD_OK)
    {
        SD_LOG("WR stream fail: lba=%lu n=%lu STA=%08lx DCOUNT=%lu DMA=%lu\n",
               (unsigned long)start_block,
               (unsigned long)nblocks,
               (unsigned long)SDIO->STA,
               (unsigned long)SDIO->DCOUNT,
               (unsigned long)SDIO_DMA_CHANNEL->CNTR);
        sdio_stream_abort_unlocked();
        return SD_DATA_TIMEOUT;
    }
    if (s_transfer_err != SD_OK)
    {
        err = s_transfer_err;
        SD_LOG("WR stream err=%d lba=%lu n=%lu STA=%08lx DCOUNT=%lu\n",
               (int)err,
               (unsigned long)start_block,
               (unsigned long)nblocks,
               (unsigned long)SDIO->STA,
               (unsigned long)SDIO->DCOUNT);
        sdio_stream_abort_unlocked();
        return err;
    }

    if (!is_last)
    {
        s_stream_next_lba = start_block + nblocks;
        return SD_OK;
    }

    SDIO->DCTRL = 0;
    SDIO->MASK = 0;
    SDIO->ICR = SDIO_ALL_DATA_FLAGS;
    s_stream_dir = SDIO_STREAM_NONE;
    s_stream_next_lba = 0U;

    sdio_send_cmd(SD_CMD_STOP_TRANSMISSION, SDIO_CMD_WAITRESP_SHORT, 0);
    err = sdio_cmd_resp_wait(SDIO_CMD_TIMEOUT_MS);
    s_card_write_busy = 1U;
    return err;
}

int usbd_msc_sector_read_stream(uint8_t busid, uint8_t lun, uint32_t sector, uint8_t *buffer,
                                uint32_t length, uint32_t total_sectors, bool is_first,
                                bool is_last)
{
    SD_Error err;
    uint32_t nblocks;

    (void)busid;
    (void)lun;

    if ((length == 0U) || ((length % SDIO_BLOCKSIZE) != 0U))
    {
        SD_LOG("MSC RD invalid len=%lu lba=%lu\n",
               (unsigned long)length,
               (unsigned long)sector);
        return -1;
    }

    nblocks = length / SDIO_BLOCKSIZE;
    app_led_activity();
    rt_mutex_take(&s_sdio_mutex, RT_WAITING_FOREVER);
    err = sdio_stream_read_chunk_unlocked(buffer,
                                          sector,
                                          nblocks,
                                          total_sectors,
                                          is_first,
                                          is_last);
    if (err != SD_OK)
        err = sdio_retry_xfer_unlocked(RT_FALSE, buffer, sector, nblocks, err);
    rt_mutex_release(&s_sdio_mutex);
    if (err != SD_OK)
    {
        SD_LOG("MSC RD stream err=%d lba=%lu len=%lu\n",
               (int)err,
               (unsigned long)sector,
               (unsigned long)length);
        return -1;
    }
    return 0;
}

int usbd_msc_sector_write_stream(uint8_t busid, uint8_t lun, uint32_t sector, uint8_t *buffer,
                                 uint32_t length, uint32_t total_sectors, bool is_first,
                                 bool is_last)
{
    SD_Error err;
    uint32_t nblocks;

    (void)busid;
    (void)lun;

    if ((length == 0U) || ((length % SDIO_BLOCKSIZE) != 0U))
    {
        SD_LOG("MSC WR invalid len=%lu lba=%lu\n",
               (unsigned long)length,
               (unsigned long)sector);
        return -1;
    }

    nblocks = length / SDIO_BLOCKSIZE;
    app_led_activity();
    rt_mutex_take(&s_sdio_mutex, RT_WAITING_FOREVER);
    err = sdio_stream_write_chunk_unlocked(buffer,
                                           sector,
                                           nblocks,
                                           total_sectors,
                                           is_first,
                                           is_last);
    if (err != SD_OK)
        err = sdio_retry_xfer_unlocked(RT_TRUE, buffer, sector, nblocks, err);
    rt_mutex_release(&s_sdio_mutex);
    if (err != SD_OK)
    {
        SD_LOG("MSC WR stream err=%d lba=%lu len=%lu\n",
               (int)err,
               (unsigned long)sector,
               (unsigned long)length);
        return -1;
    }
    return 0;
}

void usbd_msc_stream_abort(uint8_t busid, uint8_t lun)
{
    (void)busid;
    (void)lun;

    rt_mutex_take(&s_sdio_mutex, RT_WAITING_FOREVER);
    sdio_stream_abort_unlocked();
    rt_mutex_release(&s_sdio_mutex);
}

int usbd_msc_sync(uint8_t busid, uint8_t lun)
{
    SD_Error err = SD_OK;

    (void)busid;
    (void)lun;

    rt_mutex_take(&s_sdio_mutex, RT_WAITING_FOREVER);
    sdio_stream_abort_unlocked();
    if (s_card_write_busy && sdio_is_card_ready())
    {
        err = sdio_wait_card_ready();
        s_card_write_busy = 0U;
    }
    rt_mutex_release(&s_sdio_mutex);

    return (err == SD_OK) ? 0 : -1;
}
