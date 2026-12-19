#include "hid_board.h"
#include "stm32u5xx.h"

bool hid_board_init(void)
{
    RCC->AHB3ENR |= RCC_AHB3ENR_PWREN;
    (void)RCC->AHB3ENR;
    /* PB15 is also affected by the UCPD dead-battery path. */
    PWR->UCPDR |= PWR_UCPDR_UCPD_DBDIS;
    if (!(PWR->UCPDR & PWR_UCPDR_UCPD_DBDIS)) return false;
    RCC->AHB2ENR1 |= RCC_AHB2ENR1_GPIOAEN | RCC_AHB2ENR1_GPIOBEN;
    (void)RCC->AHB2ENR1;
    GPIOA->BSRR = GPIO_BSRR_BR8; /* D1 off before selecting output mode. */
    GPIOA->OTYPER &= ~GPIO_OTYPER_OT8;
    GPIOA->PUPDR &= ~GPIO_PUPDR_PUPD8;
    MODIFY_REG(GPIOA->MODER, GPIO_MODER_MODE8, GPIO_MODER_MODE8_0);
    MODIFY_REG(GPIOB->PUPDR, GPIO_PUPDR_PUPD15, GPIO_PUPDR_PUPD15_0);
    GPIOB->MODER &= ~GPIO_MODER_MODE15; /* Input. D2 stays inactive. */
    return true;
}

bool hid_board_button_down(void)
{
    return (GPIOB->IDR & GPIO_IDR_ID15) == 0;
}

void hid_board_set_armed(bool armed)
{
    GPIOA->BSRR = armed ? GPIO_BSRR_BS8 : GPIO_BSRR_BR8;
}
