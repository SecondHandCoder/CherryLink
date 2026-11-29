/*
 * Copyright (c) 2006-2026, SecondHandCoder
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author                Notes
 * 2026-11-29     SecondHandCoder       first version.
 */

#include "ch32f205_prog_bus.h"

#if (DAP_PROG != 0)

#include <rtthread.h>
#include <completion.h>
#include "ch32f205_clk.h"

#define PROG_SPI_DMA_RX_CH        DMA1_Channel4
#define PROG_SPI_DMA_TX_CH        DMA1_Channel5
#define PROG_SPI_DMA_TIMEOUT_MS   1000U
#define PROG_SPI_POLL_THRESHOLD   16U

static struct rt_completion s_spi_dma_comp;
static uint8_t s_spi_dma_comp_inited = 0U;
static uint32_t s_sw_half_cycles = 360U;

static const uint8_t s_spi_dummy_tx = 0xFFU;
static uint8_t s_spi_dummy_rx;

/**
 * @brief Delay exact CPU cycles using DWT CYCCNT.
 *
 * @param cycles Number of HCLK cycles to wait.
 */
static void prog_delay_cycles(uint32_t cycles)
{
    uint32_t start = DWT->CYCCNT;

    while ((uint32_t)(DWT->CYCCNT - start) < cycles)
    {
    }
}

/**
 * @brief Ensure DWT cycle counter and shared GPIO port clocks are enabled.
 */
static void prog_bus_common_gpio_clk_en(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    PERIPHERAL_CTRL0_RCC_EN();
    PERIPHERAL_CTRL1_RCC_EN();
    PERIPHERAL_CTRL2_RCC_EN();
    PERIPHERAL_GPIO_TCK_SWD_RCC_EN();
    PERIPHERAL_GPIO_TMS_MO_RCC_EN();
    PERIPHERAL_GPIO_TMS_MI_RCC_EN();
    PERIPHERAL_GPIO_TCK_JTAG_RCC_EN();
    PERIPHERAL_GPIO_TDI_RCC_EN();
    PERIPHERAL_GPIO_TDO_RCC_EN();
    PERIPHERAL_GPIO_RST_RCC_EN();

    /* Keep SPI1 pins high-Z so PA5/PA7 never contend with PB13/PB15 on CN1 */
    SWD_SPI_BASE->CTLR1 = 0U;
    SWD_SPI_BASE->CTLR2 = 0U;
    SWD_SPI_RCC_DIS();
    DAP_SWD_TCK_TO_AIN();
    DAP_SWD_TMS_MO_TO_AIN();
    DAP_SWD_TMS_MI_TO_AIN();
}

/**
 * @brief Release all programmer bus pins to analog input (high-Z) and stop SPI2/DMA.
 */
void prog_bus_release_all(void)
{
    prog_bus_spi_deinit();

    DAP_TCK_TO_IN();
    DAP_JTAG_TMS_TO_IN();
    DAP_JTAG_TDI_TO_IN();

    DAP_JTAG_TCK_TO_AIN();
    DAP_JTAG_TDI_TO_AIN();
    DAP_JTAG_TDO_TO_AIN();

    DAP_SWD_TCK_TO_AIN();
    DAP_SWD_TMS_MO_TO_AIN();
    DAP_SWD_TMS_MI_TO_AIN();
    DAP_RST_TO_AIN();
}

/**
 * @brief Drive target RESET line (open-drain Q1 pulled up to VEE by 10k resistor).
 *
 * @param high Non-zero releases RESET high, 0 pulls RESET low.
 */
void prog_bus_set_reset_pin(uint8_t high)
{
    PERIPHERAL_GPIO_RST_RCC_EN();
    DAP_RST_TO_OPP();
    if (high != 0U)
    {
        DAP_RST_TO_HIGH();
    }
    else
    {
        DAP_RST_TO_LOW();
    }
}

/* =========================== Hardware SPI2 + DMA =========================== */

/**
 * @brief DMA1 Channel 4 (SPI2_RX) interrupt handler for full-duplex SPI2 transfers.
 */
void DMA1_Channel4_IRQHandler(void)
{
    rt_interrupt_enter();

    if (DMA1->INTFR & DMA_TCIF4)
    {
        PROG_SPI_DMA_RX_CH->CFGR &= ~DMA_CFGR1_EN;
        PROG_SPI_DMA_TX_CH->CFGR &= ~DMA_CFGR1_EN;
        DMA1->INTFCR = DMA_CGIF4 | DMA_CGIF5;
        rt_completion_done(&s_spi_dma_comp);
    }

    rt_interrupt_leave();
}

/**
 * @brief Initialize SPI2 master and DMA1 Ch4/Ch5 for 25/95 SPI Flash/EEPROM.
 *
 * @param clk_hz    Requested SPI clock frequency in Hz.
 * @param actual_hz Output actual configured SPI clock frequency in Hz (optional).
 */
void prog_bus_spi_init(uint32_t clk_hz, uint32_t *actual_hz)
{
    static const uint16_t br_bits[7] = {
        SPI_CTLR1_BR_PRE4,   /* PCLK1 / 4   = 18.0 MHz */
        SPI_CTLR1_BR_PRE8,   /* PCLK1 / 8   =  9.0 MHz */
        SPI_CTLR1_BR_PRE16,  /* PCLK1 / 16  =  4.5 MHz */
        SPI_CTLR1_BR_PRE32,  /* PCLK1 / 32  =  2.25 MHz */
        SPI_CTLR1_BR_PRE64,  /* PCLK1 / 64  =  1.125 MHz */
        SPI_CTLR1_BR_PRE128, /* PCLK1 / 128 =  562.5 kHz */
        SPI_CTLR1_BR_PRE256, /* PCLK1 / 256 =  281.25 kHz */
    };
    static const uint16_t br_divs[7] = {4U, 8U, 16U, 32U, 64U, 128U, 256U};
    uint32_t sel_idx = 1U; /* Default 9 MHz */

    if (s_spi_dma_comp_inited == 0U)
    {
        rt_completion_init(&s_spi_dma_comp);
        s_spi_dma_comp_inited = 1U;
    }

    if (clk_hz != 0U)
    {
        uint32_t target = (clk_hz > 18000000U) ? 18000000U : clk_hz;

        sel_idx = 6U;
        for (uint32_t i = 0U; i < 7U; i++)
        {
            if ((Pclk1Clock / br_divs[i]) <= target)
            {
                sel_idx = i;
                break;
            }
        }
    }

    prog_bus_common_gpio_clk_en();

    /* Configure level-shifter directions and pins for SPI2 + CS#(TMS) */
    CTRL0_TO_OPP();
    CTRL1_TO_OPP();
    CTRL2_TO_OPP();

    DAP_SWD_TMS_TO_HIGH();
    DAP_SWD_TMS_MO_TO_OPP();
    DAP_SWD_TMS_TO_OUT();

    DAP_JTAG_TCK_TO_APP();
    DAP_TCK_TO_OUT();

    DAP_JTAG_TDI_TO_APP();
    DAP_JTAG_TDI_TO_OUT();

    DAP_JTAG_TDO_TO_FIN();

    RCC->AHBPCENR |= RCC_DMA1EN;
    JTAG_SPI_RCC_EN();

    JTAG_SPI_BASE->CTLR1 = 0U;
    JTAG_SPI_BASE->CTLR2 = 0U;
    JTAG_SPI_BASE->CTLR1 =
        SPI_CTLR1_MSTR | SPI_CTLR1_SSM | SPI_CTLR1_SSI | br_bits[sel_idx] | SPI_CTLR1_SPE;

    PROG_SPI_DMA_RX_CH->CFGR = 0U;
    PROG_SPI_DMA_TX_CH->CFGR = 0U;
    DMA1->INTFCR = DMA_CGIF4 | DMA_CGIF5;

    NVIC_SetPriority(DMA1_Channel4_IRQn, 5);
    NVIC_EnableIRQ(DMA1_Channel4_IRQn);

    if (actual_hz != RT_NULL)
    {
        *actual_hz = Pclk1Clock / br_divs[sel_idx];
    }
}

/**
 * @brief Deinitialize SPI2 peripheral and DMA1 Ch4/Ch5.
 */
void prog_bus_spi_deinit(void)
{
    NVIC_DisableIRQ(DMA1_Channel4_IRQn);
    PROG_SPI_DMA_RX_CH->CFGR = 0U;
    PROG_SPI_DMA_TX_CH->CFGR = 0U;
    DMA1->INTFCR = DMA_CGIF4 | DMA_CGIF5;

    JTAG_SPI_BASE->CTLR2 = 0U;
    JTAG_SPI_BASE->CTLR1 = 0U;
    JTAG_SPI_RCC_DIS();
}

/**
 * @brief Control SPI Flash CS# pin (CN1 TMS).
 *
 * @param active Non-zero drives CS# low (asserted), 0 drives CS# high (deasserted).
 */
void prog_bus_spi_cs(uint8_t active)
{
    if (active != 0U)
    {
        DAP_SWD_TMS_TO_LOW();
    }
    else
    {
        DAP_SWD_TMS_TO_HIGH();
    }
}

/**
 * @brief Perform a single-byte full-duplex SPI2 transfer.
 *
 * @param tx_byte Byte to transmit.
 *
 * @return Received byte.
 */
uint8_t prog_bus_spi_xfer_byte(uint8_t tx_byte)
{
    while ((JTAG_SPI_BASE->STATR & SPI_STATR_TXE) == 0U)
    {
    }
    JTAG_SPI_BASE->DATAR = tx_byte;
    while ((JTAG_SPI_BASE->STATR & SPI_STATR_RXNE) == 0U)
    {
    }
    return (uint8_t)(JTAG_SPI_BASE->DATAR & 0xFFU);
}

/**
 * @brief Perform a full-duplex SPI2 transfer (polling for short chunks, DMA for >16 bytes).
 *
 * @param tx_buf Pointer to TX data, or NULL to clock out 0xFF.
 * @param rx_buf Pointer to RX buffer, or NULL to discard RX bytes.
 * @param len    Number of bytes to transfer (<= 65535 per DMA call).
 *
 * @return 0 on success, -1 on timeout or error.
 */
int prog_bus_spi_xfer(const uint8_t *tx_buf, uint8_t *rx_buf, uint32_t len)
{
    if (len == 0U)
    {
        return 0;
    }

    if (len <= PROG_SPI_POLL_THRESHOLD)
    {
        for (uint32_t i = 0U; i < len; i++)
        {
            uint8_t tx_val = (tx_buf != RT_NULL) ? tx_buf[i] : 0xFFU;
            uint8_t rx_val = prog_bus_spi_xfer_byte(tx_val);

            if (rx_buf != RT_NULL)
            {
                rx_buf[i] = rx_val;
            }
        }
        return 0;
    }

    if (len > 65535U)
    {
        return -1;
    }

    /* Flush any stale RXNE byte before enabling DMA */
    while (JTAG_SPI_BASE->STATR & SPI_STATR_RXNE)
    {
        (void)JTAG_SPI_BASE->DATAR;
    }

    PROG_SPI_DMA_RX_CH->CFGR = 0U;
    PROG_SPI_DMA_TX_CH->CFGR = 0U;
    DMA1->INTFCR = DMA_CGIF4 | DMA_CGIF5;

    PROG_SPI_DMA_RX_CH->PADDR = (uint32_t)(&JTAG_SPI_BASE->DATAR);
    PROG_SPI_DMA_RX_CH->CNTR = len;
    if (rx_buf != RT_NULL)
    {
        PROG_SPI_DMA_RX_CH->MADDR = (uint32_t)rx_buf;
        PROG_SPI_DMA_RX_CH->CFGR = DMA_CFGR1_MINC | DMA_CFGR1_TCIE | DMA_CFGR1_PL;
    }
    else
    {
        PROG_SPI_DMA_RX_CH->MADDR = (uint32_t)&s_spi_dummy_rx;
        PROG_SPI_DMA_RX_CH->CFGR = DMA_CFGR1_TCIE | DMA_CFGR1_PL;
    }

    PROG_SPI_DMA_TX_CH->PADDR = (uint32_t)(&JTAG_SPI_BASE->DATAR);
    PROG_SPI_DMA_TX_CH->CNTR = len;
    if (tx_buf != RT_NULL)
    {
        PROG_SPI_DMA_TX_CH->MADDR = (uint32_t)tx_buf;
        PROG_SPI_DMA_TX_CH->CFGR = DMA_CFGR1_MINC | DMA_CFGR1_DIR | DMA_CFGR1_PL;
    }
    else
    {
        PROG_SPI_DMA_TX_CH->MADDR = (uint32_t)&s_spi_dummy_tx;
        PROG_SPI_DMA_TX_CH->CFGR = DMA_CFGR1_DIR | DMA_CFGR1_PL;
    }

    rt_completion_init(&s_spi_dma_comp);

    JTAG_SPI_BASE->CTLR2 |= SPI_CTLR2_RXDMAEN | SPI_CTLR2_TXDMAEN;
    PROG_SPI_DMA_RX_CH->CFGR |= DMA_CFGR1_EN;
    PROG_SPI_DMA_TX_CH->CFGR |= DMA_CFGR1_EN;

    if (rt_completion_wait(&s_spi_dma_comp, rt_tick_from_millisecond(PROG_SPI_DMA_TIMEOUT_MS)) !=
        RT_EOK)
    {
        PROG_SPI_DMA_RX_CH->CFGR &= ~DMA_CFGR1_EN;
        PROG_SPI_DMA_TX_CH->CFGR &= ~DMA_CFGR1_EN;
        JTAG_SPI_BASE->CTLR2 &= ~(SPI_CTLR2_RXDMAEN | SPI_CTLR2_TXDMAEN);
        DMA1->INTFCR = DMA_CGIF4 | DMA_CGIF5;
        return -1;
    }

    JTAG_SPI_BASE->CTLR2 &= ~(SPI_CTLR2_RXDMAEN | SPI_CTLR2_TXDMAEN);
    while (JTAG_SPI_BASE->STATR & SPI_STATR_BSY)
    {
    }

    return 0;
}

/* ======================== Software Bidirectional I2C ======================= */

static void i2c_scl_high(void)
{
    DAP_JTAG_TCK_TO_HIGH();
}

static void i2c_scl_low(void)
{
    DAP_JTAG_TCK_TO_LOW();
}

static void i2c_sda_high(void)
{
    /* Set level-shifter DIR to input (high-Z on CN1) before switching PA7 to AIN */
    DAP_SWD_TMS_TO_IN();
    DAP_SWD_TMS_MO_TO_AIN();
}

static void i2c_sda_low(void)
{
    /* Drive PA7 low before enabling level-shifter output DIR to avoid push-pull glitch */
    DAP_SWD_TMS_TO_LOW();
    DAP_SWD_TMS_MO_TO_OPP();
    DAP_SWD_TMS_TO_OUT();
}

static uint8_t i2c_sda_read(void)
{
    return (uint8_t)(DAP_SWD_TMS_READ() & 0x01U);
}

static void i2c_half_delay(void)
{
    prog_delay_cycles(s_sw_half_cycles);
}

/**
 * @brief Initialize GPIO pins and DWT timing for software I2C (TCK=SCL, TMS=SDA).
 *
 * @param clk_hz    Requested I2C clock frequency (100000 or 400000 Hz typical).
 * @param actual_hz Output actual configured I2C frequency (optional).
 */
void prog_bus_i2c_init(uint32_t clk_hz, uint32_t *actual_hz)
{
    uint32_t freq = (clk_hz == 0U) ? 100000U : clk_hz;
    uint32_t half;

    if (freq > 400000U)
    {
        freq = 400000U;
    }
    else if (freq < 20000U)
    {
        freq = 20000U;
    }

    half = SystemCoreClock / (2U * freq);
    if (half > 24U)
    {
        half -= 24U;
    }
    s_sw_half_cycles = half;

    prog_bus_spi_deinit();
    prog_bus_common_gpio_clk_en();

    CTRL0_TO_OPP();
    CTRL1_TO_OPP();
    CTRL2_TO_OPP();

    /* TDI high-Z */
    DAP_JTAG_TDI_TO_IN();
    DAP_JTAG_TDI_TO_AIN();
    DAP_JTAG_TDO_TO_AIN();

    /* SCL idle high */
    DAP_JTAG_TCK_TO_HIGH();
    DAP_JTAG_TCK_TO_OPP();
    DAP_TCK_TO_OUT();

    /* SDA open-drain release (PA6 always listening on U2.B2->A2) */
    DAP_SWD_TMS_MI_TO_FIN();
    i2c_sda_high();

    if (actual_hz != RT_NULL)
    {
        *actual_hz = freq;
    }
}

/**
 * @brief Release software I2C pins.
 */
void prog_bus_i2c_deinit(void)
{
    i2c_sda_high();
    DAP_TCK_TO_IN();
    DAP_JTAG_TCK_TO_AIN();
}

/**
 * @brief Emit I2C START / Repeated-START condition.
 */
void prog_bus_i2c_start(void)
{
    i2c_sda_high();
    i2c_scl_high();
    i2c_half_delay();
    i2c_sda_low();
    i2c_half_delay();
    i2c_scl_low();
    i2c_half_delay();
}

/**
 * @brief Emit I2C STOP condition.
 */
void prog_bus_i2c_stop(void)
{
    i2c_scl_low();
    i2c_sda_low();
    i2c_half_delay();
    i2c_scl_high();
    i2c_half_delay();
    i2c_sda_high();
    i2c_half_delay();
}

/**
 * @brief Transmit one byte over software I2C and sample slave ACK.
 *
 * @param data Byte to transmit (MSB first).
 * @param ack  Output 1 if slave ACKed (SDA low), 0 if NACKed.
 *
 * @return 0 on completion.
 */
int prog_bus_i2c_write_byte(uint8_t data, uint8_t *ack)
{
    uint8_t ack_val;

    for (uint8_t bit = 0U; bit < 8U; bit++)
    {
        if (data & 0x80U)
        {
            i2c_sda_high();
        }
        else
        {
            i2c_sda_low();
        }
        data <<= 1U;
        i2c_half_delay();
        i2c_scl_high();
        i2c_half_delay();
        i2c_scl_low();
    }

    /* 9th clock: release SDA and sample ACK */
    i2c_sda_high();
    i2c_half_delay();
    i2c_scl_high();
    i2c_half_delay();
    ack_val = (i2c_sda_read() == 0U) ? 1U : 0U;
    i2c_scl_low();

    if (ack != RT_NULL)
    {
        *ack = ack_val;
    }
    return 0;
}

/**
 * @brief Receive one byte over software I2C and drive master ACK/NACK.
 *
 * @param send_ack Non-zero sends ACK (SDA low), 0 sends NACK (SDA high).
 *
 * @return Received byte.
 */
uint8_t prog_bus_i2c_read_byte(uint8_t send_ack)
{
    uint8_t data = 0U;

    i2c_sda_high();
    for (uint8_t bit = 0U; bit < 8U; bit++)
    {
        i2c_half_delay();
        i2c_scl_high();
        i2c_half_delay();
        data = (uint8_t)((data << 1U) | i2c_sda_read());
        i2c_scl_low();
    }

    if (send_ack != 0U)
    {
        i2c_sda_low();
    }
    else
    {
        i2c_sda_high();
    }
    i2c_half_delay();
    i2c_scl_high();
    i2c_half_delay();
    i2c_scl_low();
    i2c_sda_high();

    return data;
}

/* ======================== Software Microwire (93xx) ======================== */

/**
 * @brief Initialize GPIO pins and timing for 4-wire Microwire (CS active high).
 *
 * @param clk_hz    Requested SK clock frequency in Hz.
 * @param actual_hz Output actual configured frequency (optional).
 */
void prog_bus_mw_init(uint32_t clk_hz, uint32_t *actual_hz)
{
    uint32_t freq = (clk_hz == 0U) ? 500000U : clk_hz;
    uint32_t half;

    if (freq > 1000000U)
    {
        freq = 1000000U;
    }
    else if (freq < 20000U)
    {
        freq = 20000U;
    }

    half = SystemCoreClock / (2U * freq);
    if (half > 16U)
    {
        half -= 16U;
    }
    s_sw_half_cycles = half;

    prog_bus_spi_deinit();
    prog_bus_common_gpio_clk_en();

    CTRL0_TO_OPP();
    CTRL1_TO_OPP();
    CTRL2_TO_OPP();

    /* CS (TMS) idle LOW (active high for 93xx) */
    DAP_SWD_TMS_TO_LOW();
    DAP_SWD_TMS_MO_TO_OPP();
    DAP_SWD_TMS_TO_OUT();

    /* SK (TCK) idle LOW */
    DAP_JTAG_TCK_TO_LOW();
    DAP_JTAG_TCK_TO_OPP();
    DAP_TCK_TO_OUT();

    /* DI (TDI) idle LOW */
    DAP_JTAG_TDI_TO_LOW();
    DAP_JTAG_TDI_TO_OPP();
    DAP_JTAG_TDI_TO_OUT();

    /* DO (TDO) floating input */
    DAP_JTAG_TDO_TO_FIN();

    if (actual_hz != RT_NULL)
    {
        *actual_hz = freq;
    }
}

/**
 * @brief Deinitialize Microwire GPIO pins.
 */
void prog_bus_mw_deinit(void)
{
    DAP_SWD_TMS_TO_LOW();
    DAP_JTAG_TCK_TO_LOW();
    DAP_JTAG_TDI_TO_LOW();
}

/**
 * @brief Control Microwire CS line (active HIGH).
 *
 * @param high Non-zero asserts CS high, 0 pulls CS low.
 */
void prog_bus_mw_cs(uint8_t high)
{
    if (high != 0U)
    {
        DAP_SWD_TMS_TO_HIGH();
    }
    else
    {
        DAP_SWD_TMS_TO_LOW();
    }
    prog_delay_cycles(s_sw_half_cycles);
}

/**
 * @brief Shift out N bits MSB-first on Microwire DI/SK.
 *
 * @param data  Value containing bits in lowest nbits positions.
 * @param nbits Number of bits to shift (1..32).
 */
void prog_bus_mw_write_bits(uint32_t data, uint8_t nbits)
{
    for (int8_t i = (int8_t)(nbits - 1U); i >= 0; i--)
    {
        if ((data >> (uint8_t)i) & 1U)
        {
            DAP_JTAG_TDI_TO_HIGH();
        }
        else
        {
            DAP_JTAG_TDI_TO_LOW();
        }
        prog_delay_cycles(s_sw_half_cycles);
        DAP_JTAG_TCK_TO_HIGH();
        prog_delay_cycles(s_sw_half_cycles);
        DAP_JTAG_TCK_TO_LOW();
    }
}

/**
 * @brief Shift in N bits MSB-first from Microwire DO/SK.
 *
 * @param nbits Number of bits to read (1..32).
 *
 * @return Read value aligned to LSB.
 */
uint32_t prog_bus_mw_read_bits(uint8_t nbits)
{
    uint32_t val = 0U;

    for (uint8_t i = 0U; i < nbits; i++)
    {
        prog_delay_cycles(s_sw_half_cycles);
        DAP_JTAG_TCK_TO_HIGH();
        prog_delay_cycles(s_sw_half_cycles);
        val = (val << 1U) | (uint32_t)(DAP_JTAG_TDO_READ() & 0x01U);
        DAP_JTAG_TCK_TO_LOW();
    }
    return val;
}

/**
 * @brief Sample Microwire DO pin state for Ready(1)/Busy(0) polling.
 *
 * @return 1 if DO is high (Ready), 0 if DO is low (Busy).
 */
uint8_t prog_bus_mw_read_do(void)
{
    return (uint8_t)(DAP_JTAG_TDO_READ() & 0x01U);
}

#endif /* DAP_PROG != 0 */
