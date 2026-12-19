#include "nor_ospi.h"
#include "stm32u5xx.h"

/* Initial phase-09 path: 4 MHz reset SYSCLK / 4 = 1 MHz SPI clock.
   Every controller wait is bounded. This driver only uses indirect 1-1-1
   transfers; higher speed and quad mode need a measured board validation. */
#define OSPI_WAIT_POLLS 100000u

static void pin_af(GPIO_TypeDef *port, unsigned int pin, uint32_t af)
{
    const uint32_t shift = 2u * pin;
    const uint32_t mask = 3u << shift;
    port->OTYPER &= ~(1u << pin);
    port->OSPEEDR = (port->OSPEEDR & ~mask) | mask;
    port->PUPDR &= ~mask;
    uint32_t index = pin / 8u;
    uint32_t af_shift = 4u * (pin % 8u);
    port->AFR[index] = (port->AFR[index] & ~(15u << af_shift)) | (af << af_shift);
    port->MODER = (port->MODER & ~mask) | (2u << shift);
}

bool nor_ospi_init(struct nor_ospi *a)
{
    a->ready = false;
    a->last_id[0] = a->last_id[1] = a->last_id[2] = 0;
    RCC->AHB2ENR1 |= RCC_AHB2ENR1_GPIOAEN | RCC_AHB2ENR1_GPIOBEN |
                      RCC_AHB2ENR1_OCTOSPIMEN;
    RCC->AHB2ENR2 |= RCC_AHB2ENR2_OCTOSPI1EN;
    (void)RCC->AHB2ENR2;
    GPIOA->BSRR = GPIO_BSRR_BS4; /* Chip select idle high before AF selection. */
    pin_af(GPIOA, 4, 3);   /* P1_NCS */
    pin_af(GPIOA, 6, 10);  /* P1_IO3 */
    pin_af(GPIOA, 7, 10);  /* P1_IO2 */
    pin_af(GPIOB, 0, 10);  /* P1_IO1 */
    pin_af(GPIOB, 1, 10);  /* P1_IO0 */
    pin_af(GPIOB, 10, 10); /* P1_CLK */

    RCC->AHB2RSTR2 |= RCC_AHB2RSTR2_OCTOSPI1RST;
    RCC->AHB2RSTR2 &= ~RCC_AHB2RSTR2_OCTOSPI1RST;
    RCC->AHB2RSTR1 |= RCC_AHB2RSTR1_OCTOSPIMRST;
    RCC->AHB2RSTR1 &= ~RCC_AHB2RSTR1_OCTOSPIMRST;
    RCC->CCIPR2 &= ~RCC_CCIPR2_OCTOSPISEL; /* SYSCLK, verified by nor_run. */
    OCTOSPIM->CR = 0;
    OCTOSPIM->PCR[0] = OCTOSPIM_PCR_CLKEN | OCTOSPIM_PCR_NCSEN |
                        OCTOSPIM_PCR_IOLEN; /* All sources OCTOSPI1. */
    OCTOSPI1->CR = 0;
    OCTOSPI1->DCR1 = OCTOSPI_DCR1_DLYBYP |
                       (4u << OCTOSPI_DCR1_CSHT_Pos) |
                       (23u << OCTOSPI_DCR1_DEVSIZE_Pos);
    OCTOSPI1->DCR2 = 3; /* Kernel clock / (3+1). */
    OCTOSPI1->CR = OCTOSPI_CR_EN;
    a->ready = (OCTOSPI1->CR & OCTOSPI_CR_EN) != 0;
    return a->ready;
}

static bool wait_for(uint32_t mask, bool set)
{
    for (uint32_t i = 0; i < OSPI_WAIT_POLLS; ++i) {
        uint32_t flags = OCTOSPI1->SR;
        if (flags & OCTOSPI_SR_TEF) return false;
        if (((flags & mask) != 0) == set) return true;
    }
    return false;
}

static bool command(void *context, uint8_t opcode, uint32_t address,
                    const uint8_t *tx, uint8_t *rx, size_t length)
{
    struct nor_ospi *a = context;
    if (!a->ready || !wait_for(OCTOSPI_SR_BUSY, false)) return false;
    bool has_address = opcode == 0x03 || opcode == 0x02 || opcode == 0x20;
    bool data_read = opcode == 0x9f || opcode == 0x05 || opcode == 0x03;
    bool data_write = opcode == 0x02;
    if (!(has_address || opcode == 0x9f || opcode == 0x05 || opcode == 0x06) ||
        (data_read && (!rx || !length || length > NOR_PAGE)) ||
        (data_write && (!tx || !length || length > NOR_PAGE)) ||
        (!data_read && !data_write && length)) return false;

    OCTOSPI1->FCR = OCTOSPI_FCR_CTCF | OCTOSPI_FCR_CTEF;
    OCTOSPI1->CR = OCTOSPI_CR_EN | (data_read ? OCTOSPI_CR_FMODE_0 : 0u);
    OCTOSPI1->CCR = OCTOSPI_CCR_IMODE_0 |
                    (has_address ? OCTOSPI_CCR_ADMODE_0 | OCTOSPI_CCR_ADSIZE_1 : 0u) |
                    ((data_read || data_write) ? OCTOSPI_CCR_DMODE_0 : 0u);
    OCTOSPI1->TCR = 0;
    if (data_read || data_write) OCTOSPI1->DLR = (uint32_t)length - 1u;
    OCTOSPI1->IR = opcode;
    if (has_address) OCTOSPI1->AR = address;
    volatile uint8_t *data_reg = (volatile uint8_t *)&OCTOSPI1->DR;
    if (data_read) {
        for (size_t i = 0; i < length; ++i) {
            if (!wait_for(OCTOSPI_SR_FTF, true)) return false;
            rx[i] = *data_reg;
        }
    } else if (data_write) {
        for (size_t i = 0; i < length; ++i) {
            if (!wait_for(OCTOSPI_SR_FTF, true)) return false;
            *data_reg = tx[i];
        }
    }
    if (!wait_for(OCTOSPI_SR_TCF, true) || !wait_for(OCTOSPI_SR_BUSY, false))
        return false;
    OCTOSPI1->FCR = OCTOSPI_FCR_CTCF;
    if (opcode == 0x9f && length == 3) {
        for (unsigned int i = 0; i < 3; ++i) a->last_id[i] = rx[i];
    }
    return true;
}

struct nor_bus nor_ospi_bus(struct nor_ospi *adapter)
{
    return (struct nor_bus){adapter, command};
}
