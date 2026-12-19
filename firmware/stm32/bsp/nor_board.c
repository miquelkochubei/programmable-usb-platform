#include "nor_ospi.h"
#include "stm32u5xx.h"

enum { NOR_STAGE_CLOCK = 1, NOR_STAGE_CONTROLLER = 2,
       NOR_STAGE_ID = 3, NOR_STAGE_READ = 4, NOR_STAGE_DONE = 5 };
struct nor_report {
    uint32_t stage;
    uint32_t error;
    uint32_t jedec_id;
    uint8_t first_bytes[16];
};
volatile struct nor_report g_nor;

static bool reset_clock_ok(void)
{
    const uint32_t config = RCC->ICSCR1;
    const uint32_t range = (config & RCC_ICSCR1_MSIRGSEL)
        ? (config & RCC_ICSCR1_MSISRANGE) >> RCC_ICSCR1_MSISRANGE_Pos
        : (RCC->CSR & RCC_CSR_MSISSRANGE) >> RCC_CSR_MSISSRANGE_Pos;
    return range == 4u && !(RCC->CFGR2 & RCC_CFGR2_HPRE) &&
           (RCC->CFGR1 & RCC_CFGR1_SWS) == 0u;
}

void nor_run(void)
{
    g_nor.stage = NOR_STAGE_CLOCK;
    if (!reset_clock_ok()) {
        g_nor.error = NOR_IO;
        return;
    }
    struct nor_ospi adapter;
    g_nor.stage = NOR_STAGE_CONTROLLER;
    if (!nor_ospi_init(&adapter)) {
        g_nor.error = NOR_IO;
        return;
    }
    struct nor flash;
    nor_init(&flash, nor_ospi_bus(&adapter));
    g_nor.stage = NOR_STAGE_ID;
    g_nor.error = nor_identify(&flash);
    g_nor.jedec_id = (uint32_t)adapter.last_id[0] |
                     ((uint32_t)adapter.last_id[1] << 8) |
                     ((uint32_t)adapter.last_id[2] << 16);
    if (g_nor.error != NOR_OK) return;
    uint8_t sample[16];
    g_nor.stage = NOR_STAGE_READ;
    g_nor.error = nor_read(&flash, 0, sample, sizeof sample);
    if (g_nor.error != NOR_OK) return;
    for (unsigned int i = 0; i < sizeof sample; ++i) g_nor.first_bytes[i] = sample[i];
    g_nor.stage = NOR_STAGE_DONE;
}
