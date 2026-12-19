#include "clock.h"

/* STM32U5A5, TrustZone disabled. Read SWS (actual source), not SW (request). */
#define RCC_BASE_NS UINT32_C(0x46020C00)
#define RCC_CR_MSISRDY (UINT32_C(1) << 2)
#define RCC_CFGR1_SWS (UINT32_C(3) << 2)
#define RCC_CSR_RESET_FLAGS UINT32_C(0xFE000000)

uint32_t bsp_read_reset_flags(void)
{
    /* STM32U5A5 RCC_CSR[31:25]. Keep simultaneous flags and leave RMVF alone. */
    const uint32_t csr = *(const volatile uint32_t *)(RCC_BASE_NS + 0xF4u);
    return csr & RCC_CSR_RESET_FLAGS;
}

struct clock_status bsp_read_clock(void)
{
    const uint32_t cr = *(const volatile uint32_t *)(RCC_BASE_NS + 0x00u);
    const uint32_t cfgr1 = *(const volatile uint32_t *)(RCC_BASE_NS + 0x1Cu);
    return (struct clock_status){
        .msis_selected = (cfgr1 & RCC_CFGR1_SWS) == 0u,
        .msis_ready = (cr & RCC_CR_MSISRDY) != 0u,
    };
}
