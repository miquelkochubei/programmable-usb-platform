#include "stm32u5xx.h"
#include "tusb.h"
#include "usb_diag.h" /* usb_run declaration */
#if defined(HID_LAB_IMAGE) || defined(COMPOSITE_LAB_IMAGE)
#include "hid_board.h"
#include "hid_lab_usb.h"
#endif
#include "usb_irq.h"

_Static_assert(OTG_HS_IRQn == REV0_OTG_IRQ, "startup vector and device header disagree");
_Static_assert(FLASH_BASE == 0x08000000u, "requires internal flash, TrustZone off");

uint32_t SystemCoreClock = 4000000u;
static volatile uint32_t milliseconds;
extern volatile struct boot_report g_boot;

void SysTick_Handler(void)
{
    ++milliseconds;
    /* DWC2 reset can wait for the AHB/PHY indefinitely. Keep the failing
       stage visible over SWD if initialization stalls with interrupts enabled. */
    if (g_boot.stage == BOOT_USB_STACK && milliseconds >= 1000u) {
        g_boot.error = BOOT_COMPONENT_TIMEOUT;
        for (;;) {
            __WFI();
        }
    }
}

uint32_t tusb_time_millis_api(void)
{
    return milliseconds;
}

void OTG_HS_IRQHandler(void)
{
    tusb_int_handler(0, true);
}

static bool wait_bits(volatile const uint32_t *reg, uint32_t mask, uint32_t value)
{
    /* This is a poll limit. The core frequency changes during initialization. */
    for (uint32_t i = 0; i < 1000000u; ++i) {
        if ((*reg & mask) == value) {
            return true;
        }
    }
    return false;
}

static bool start_clock(volatile struct boot_report *report)
{
    report->stage = BOOT_USB_POWER;
    RCC->AHB3ENR |= RCC_AHB3ENR_PWREN;
    (void)RCC->AHB3ENR;
    /* VOS range 1 with boost. Leave the board's regulator selection alone. */
    PWR->VOSR |= PWR_VOSR_VOS | PWR_VOSR_BOOSTEN;
    const uint32_t active = PWR_SVMSR_ACTVOSRDY | PWR_SVMSR_ACTVOS;
    if (!wait_bits(&PWR->VOSR, PWR_VOSR_VOSRDY, PWR_VOSR_VOSRDY) ||
        !wait_bits(&PWR->SVMSR, active, active)) {
        return false;
    }

    report->stage = BOOT_USB_HSE;
    RCC->CR |= RCC_CR_HSEON;
    if (!wait_bits(&RCC->CR, RCC_CR_HSERDY, RCC_CR_HSERDY)) {
        return false;
    }

    report->stage = BOOT_USB_FLASH;
    MODIFY_REG(FLASH->ACR, FLASH_ACR_LATENCY, FLASH_ACR_LATENCY_4WS);
    if (!wait_bits(&FLASH->ACR, FLASH_ACR_LATENCY, FLASH_ACR_LATENCY_4WS)) {
        return false;
    }

    report->stage = BOOT_USB_PLL;
    /* Reset AHB/APB dividers, Y1 = 16 MHz, M = MBOOST = 1, N = 20,
       P = Q = R = 2. Enable only the 160 MHz R output. */
    if (!wait_bits(&RCC->CR, RCC_CR_PLL1ON | RCC_CR_PLL1RDY, 0)) {
        return false;
    }
    RCC->PLL1CFGR = RCC_PLL1CFGR_PLL1SRC | RCC_PLL1CFGR_PLL1RGE | RCC_PLL1CFGR_PLL1REN;
    RCC->PLL1DIVR = (19u << RCC_PLL1DIVR_PLL1N_Pos) | (1u << RCC_PLL1DIVR_PLL1P_Pos) |
                     (1u << RCC_PLL1DIVR_PLL1Q_Pos) | (1u << RCC_PLL1DIVR_PLL1R_Pos);
    RCC->CR |= RCC_CR_PLL1ON;
    if (!wait_bits(&RCC->CR, RCC_CR_PLL1RDY, RCC_CR_PLL1RDY) ||
        !wait_bits(&PWR->VOSR, PWR_VOSR_BOOSTRDY, PWR_VOSR_BOOSTRDY)) {
        return false;
    }

    report->stage = BOOT_USB_SYSCLK;
    RCC->CFGR1 |= RCC_CFGR1_SW;
    if (!wait_bits(&RCC->CFGR1, RCC_CFGR1_SWS, RCC_CFGR1_SWS)) {
        return false;
    }
    SystemCoreClock = 160000000u;
    return true;
}

static bool start_phy(void)
{
    RCC->APB3ENR |= RCC_APB3ENR_SYSCFGEN;
    (void)RCC->APB3ENR;
    RCC->CCIPR2 &= ~RCC_CCIPR2_USBPHYCSEL; /* HSE directly to the internal HS PHY. */
    MODIFY_REG(SYSCFG->OTGHSPHYCR, SYSCFG_OTGHSPHYCR_CLKSEL,
               SYSCFG_OTGHSPHYCR_CLKSEL_0 | SYSCFG_OTGHSPHYCR_CLKSEL_1);
    RCC->AHB2ENR1 |= RCC_AHB2ENR1_GPIOAEN | RCC_AHB2ENR1_OTGEN | RCC_AHB2ENR1_USBPHYCEN;
    (void)RCC->AHB2ENR1;

    /* PA11 DM and PA12 DP only. No ID or VBUS sense on REV0. */
    MODIFY_REG(GPIOA->AFR[1], GPIO_AFRH_AFSEL11 | GPIO_AFRH_AFSEL12,
               (10u << GPIO_AFRH_AFSEL11_Pos) | (10u << GPIO_AFRH_AFSEL12_Pos));
    GPIOA->PUPDR &= ~(GPIO_PUPDR_PUPD11 | GPIO_PUPDR_PUPD12);
    MODIFY_REG(GPIOA->OSPEEDR, GPIO_OSPEEDR_OSPEED11 | GPIO_OSPEEDR_OSPEED12,
               GPIO_OSPEEDR_OSPEED11_1 | GPIO_OSPEEDR_OSPEED12_1);
    MODIFY_REG(GPIOA->MODER, GPIO_MODER_MODE11 | GPIO_MODER_MODE12,
               GPIO_MODER_MODE11_1 | GPIO_MODER_MODE12_1);

    PWR->SVMCR |= PWR_SVMCR_USV;
    PWR->VOSR |= PWR_VOSR_USBPWREN | PWR_VOSR_USBBOOSTEN;
    if (!wait_bits(&PWR->VOSR, PWR_VOSR_USBBOOSTRDY, PWR_VOSR_USBBOOSTRDY)) {
        return false;
    }
    SYSCFG->OTGHSPHYCR |= SYSCFG_OTGHSPHYCR_EN;
    return true;
}

void usb_run(volatile struct boot_report *report)
{
    if (!start_clock(report)) {
        report->error = BOOT_COMPONENT_TIMEOUT;
        return;
    }
    report->stage = BOOT_USB_PHY;
    if (!start_phy()) {
        report->error = BOOT_COMPONENT_TIMEOUT;
        return;
    }
#if defined(HID_LAB_IMAGE) || defined(COMPOSITE_LAB_IMAGE)
    if (!hid_board_init()) {
        report->error = BOOT_USB_INIT_ERROR;
        return;
    }
    hid_lab_usb_init(milliseconds, hid_board_button_down());
#endif
    report->stage = BOOT_USB_STACK;
    SCB->VTOR = FLASH_BASE;
    __DSB();
    __ISB();
    if (SysTick_Config(SystemCoreClock / 1000u) != 0u) {
        report->error = BOOT_USB_INIT_ERROR;
        return;
    }
    NVIC_SetPriority(SysTick_IRQn, 0);
    NVIC_SetPriority(OTG_HS_IRQn, 1);
    const tusb_rhport_init_t port = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_HIGH};
    if (!tusb_rhport_init(0, &port)) {
        SysTick->CTRL = 0;
        report->error = BOOT_USB_INIT_ERROR;
        return;
    }

    report->stage = BOOT_READY;
    for (;;) {
        tud_task();
#if defined(HID_LAB_IMAGE) || defined(COMPOSITE_LAB_IMAGE)
        hid_lab_usb_poll(milliseconds, hid_board_button_down());
        hid_board_set_armed(hid_lab_usb_armed());
#ifdef COMPOSITE_LAB_IMAGE
        usb_diag_poll(report);
#endif
#elif defined(USB_DIAG)
        usb_diag_poll(report);
#endif
        __WFI(); /* SysTick also wakes us if an event arrived just before sleep. */
    }
}
