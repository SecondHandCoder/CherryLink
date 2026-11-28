#ifndef __CH32F205_DAP_H
#define __CH32F205_DAP_H

#include <rtthread.h>
#include <stdint.h>
#include <stdbool.h>

/* transmission parameter settings */
typedef struct
{
    uint32_t spi_clk;           /* spi clock frequency unit khz */
    uint16_t spi_clk_prescaler; /* spi clock prescaler */
    void (*time_delay)(void);   /* delay function of IO simulation clock line */
} clk_config_t;

extern void ch32f205_dap_init(void);
extern void ch32f205_dap_deinit(void);
extern void dap_swd_io_reconfig(void);
extern void dap_jtag_io_reconfig(void);
extern void dap_gpio_init(void);

extern void dap_swd_gpio_init(void);
extern void dap_swd_gpio_deinit(void);
extern void dap_swd_trans_init(void);
extern void dap_swd_trans_deinit(void);
extern void *dap_swd_trans_interface_init(uint16_t clk);

extern void dap_jtag_gpio_init(void);
extern void dap_jtag_gpio_deinit(void);
extern void dap_jtag_trans_init(void);
extern void dap_jtag_trans_deinit(void);
extern void *dap_jtag_trans_interface_init(uint16_t clk);

extern void delay_swd_4500khz(void);
extern void delay_swd_2250khz(void);
extern void delay_swd_1125khz(void);
extern void delay_swd_562khz(void);
extern void delay_jtag_4500khz(void);
extern void delay_jtag_2250khz(void);
extern void delay_jtag_1125khz(void);
extern void delay_jtag_562khz(void);
extern void delay_jtag_281khz(void);

#endif