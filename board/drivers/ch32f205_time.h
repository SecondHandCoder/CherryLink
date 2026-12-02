#ifndef __CH32F205_TIME_H__
#define __CH32F205_TIME_H__

#include "ch32f20x.h"
#include "rtthread.h"

#ifdef __cplusplus
extern "C"
{
#endif

    // TIME STAMP (TIM3[31:16] + TIM2[15:0], 144 MHz free-running)
    __STATIC_FORCEINLINE uint32_t dap_get_cur_tick(void)
    {
        uint16_t hi1;
        uint16_t lo;
        uint16_t hi2;

        do
        {
            hi1 = TIM3->CNT;
            lo = TIM2->CNT;
            hi2 = TIM3->CNT;
        } while (hi1 != hi2);

        return ((uint32_t)hi1 << 16U) | (uint32_t)lo;
    }

    __STATIC_FORCEINLINE void dap_delay_cycles(uint16_t cycles)
    {
        uint16_t start = TIM2->CNT;

        while ((uint16_t)(TIM2->CNT - start) < cycles)
        {
        }
    }

    extern void dap_timestamp_init(void);
    extern void rt_hw_us_delay(rt_uint32_t us);
    extern bool dap_wait_us_noblock(uint32_t pre_ticks, uint32_t us);

#ifdef __cplusplus
}
#endif

#endif
