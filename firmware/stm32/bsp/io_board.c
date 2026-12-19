#include "io_board.h"
#include "io_diag.h"
#include "stm32u5xx.h"

#define RESET_HZ 4000000u
#define TIMER_HZ 100000u

_Static_assert(TIM1_UP_IRQn == REV0_TIM1_UP_IRQ, "TIM1 update vector");
_Static_assert(FLASH_BASE == 0x08000000u, "internal flash, TrustZone disabled");
_Static_assert(RESET_HZ % TIMER_HZ == 0 && TIMER_HZ % 1000u == 0, "timer divisors");

volatile struct io_report g_io;
static volatile uint32_t milliseconds;
static volatile uint32_t timer_updates;

void SysTick_Handler(void)
{
    ++milliseconds;
}

void TIM1_UP_IRQHandler(void)
{
    /* TIM1 is dedicated to update events in this image. */
    if (TIM1->SR & TIM_SR_UIF) {
        TIM1->SR = 0;
        ++timer_updates;
    }
}

static bool reset_clock_ok(void)
{
    /* boot_run already checked MSIS selection and ready status. Range 4
       is nominally 4 MHz. The APB2 timer and core use undivided clocks. */
    const uint32_t config = RCC->ICSCR1;
    const uint32_t range = (config & RCC_ICSCR1_MSIRGSEL)
        ? (config & RCC_ICSCR1_MSISRANGE) >> RCC_ICSCR1_MSISRANGE_Pos
        : (RCC->CSR & RCC_CSR_MSISSRANGE) >> RCC_CSR_MSISSRANGE_Pos;
    return range == 4u && !(RCC->CFGR2 & (RCC_CFGR2_HPRE | RCC_CFGR2_PPRE2));
}

static void leds(uint32_t mask)
{
    GPIOA->BSRR = (mask & IO_LED_BUTTON) ? GPIO_BSRR_BS8 : GPIO_BSRR_BR8;
    GPIOB->BSRR = (mask & IO_LED_HEARTBEAT) ? GPIO_BSRR_BS14 : GPIO_BSRR_BR14;
}

static bool button_down(void)
{
    return (GPIOB->IDR & GPIO_IDR_ID15) == 0;
}

static bool configure_pins(void)
{
    RCC->AHB3ENR |= RCC_AHB3ENR_PWREN;
    (void)RCC->AHB3ENR;
    /* DS13543 p.160 note 4. PB14 high can pull PB15 low via UCPD.
       Confirm the dead-battery path is disabled before driving either LED. */
    PWR->UCPDR |= PWR_UCPDR_UCPD_DBDIS;
    if (!(PWR->UCPDR & PWR_UCPDR_UCPD_DBDIS)) {
        return false;
    }

    RCC->AHB2ENR1 |= RCC_AHB2ENR1_GPIOAEN | RCC_AHB2ENR1_GPIOBEN;
    (void)RCC->AHB2ENR1;
    leds(0); /* Preload low before enabling push-pull outputs. */
    GPIOA->OTYPER &= ~GPIO_OTYPER_OT8;
    GPIOB->OTYPER &= ~GPIO_OTYPER_OT14;
    GPIOA->PUPDR &= ~GPIO_PUPDR_PUPD8;
    MODIFY_REG(GPIOB->PUPDR, GPIO_PUPDR_PUPD14 | GPIO_PUPDR_PUPD15, GPIO_PUPDR_PUPD15_0);
    MODIFY_REG(GPIOA->MODER, GPIO_MODER_MODE8, GPIO_MODER_MODE8_0);
    MODIFY_REG(GPIOB->MODER, GPIO_MODER_MODE14 | GPIO_MODER_MODE15, GPIO_MODER_MODE14_0);
    return true;
}

static void start_timer(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_TIM1EN;
    (void)RCC->APB2ENR;
    RCC->APB2RSTR |= RCC_APB2RSTR_TIM1RST;
    RCC->APB2RSTR &= ~RCC_APB2RSTR_TIM1RST;
    TIM1->CR1 = TIM_CR1_URS;
    TIM1->PSC = RESET_HZ / TIMER_HZ - 1u;
    TIM1->ARR = (TIMER_HZ / 1000u) * IO_TIMER_MS - 1u;
    TIM1->EGR = TIM_EGR_UG; /* Load prescaler without requesting an update IRQ. */
    TIM1->SR = 0;
    NVIC_ClearPendingIRQ(TIM1_UP_IRQn);
    NVIC_SetPriority(TIM1_UP_IRQn, 1);
    NVIC_EnableIRQ(TIM1_UP_IRQn);
    TIM1->DIER = TIM_DIER_UIE;
    TIM1->CR1 |= TIM_CR1_CEN;
}

void io_run(void)
{
    if (!reset_clock_ok()) {
        io_fail(&g_io, IO_CLOCK_CONFIG);
        return;
    }
    if (!configure_pins()) {
        io_fail(&g_io, IO_PIN_GUARD);
        return;
    }

    struct io_state state;
    io_start(&state, &g_io, 0, 0, button_down());
    SCB->VTOR = FLASH_BASE;
    __DSB();
    __ISB();
    if (SysTick_Config(RESET_HZ / 1000u) != 0u) {
        io_fail(&g_io, IO_TICK_CONFIG);
        return;
    }
    NVIC_SetPriority(SysTick_IRQn, 0);
    start_timer();

    uint32_t applied = 0;
    while (g_io.error == IO_OK) {
        __WFI();
        if (!(PWR->UCPDR & PWR_UCPDR_UCPD_DBDIS)) {
            io_fail(&g_io, IO_PIN_GUARD);
            break;
        }
        /* Each counter has one ISR writer. A tick between the two aligned
           loads can skew the sample by one step, below the stall limits. */
        const uint32_t ms = milliseconds;
        const uint32_t updates = timer_updates;
        io_step(&state, &g_io, ms, updates, button_down());
        if (applied != g_io.leds) {
            applied = g_io.leds;
            leds(applied);
        }
    }

    leds(0);
    TIM1->DIER = 0;
    TIM1->CR1 = 0;
    NVIC_DisableIRQ(TIM1_UP_IRQn);
    SysTick->CTRL = 0;
}
