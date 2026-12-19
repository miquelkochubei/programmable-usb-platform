#include "boot.h"
#include "clock.h"

void boot_run(volatile struct boot_report *report, uint32_t marker)
{
    /* Sample the entire report before overwriting any of its .bss words. */
    const uint32_t initial_stage = report->stage;
    const uint32_t initial_error = report->error;
    const uint32_t initial_flags = report->reset_flags;
    report->stage = BOOT_CHECK_RAM;
    report->reset_flags = bsp_read_reset_flags();
    if (marker != BOOT_MARKER) {
        report->error = BOOT_DATA_ERROR;
        return;
    }
    if (initial_stage != BOOT_RESET || initial_error != BOOT_OK || initial_flags != 0u) {
        report->error = BOOT_BSS_ERROR;
        return;
    }

    report->stage = BOOT_CHECK_CLOCK;
    /* Require two consecutive ready samples within a fixed number of polls. */
    bool previous_ready = false;
    for (unsigned int i = 0; i < BOOT_CLOCK_POLL_LIMIT; ++i) {
        const struct clock_status clock = bsp_read_clock();
        if (!clock.msis_selected) {
            report->error = BOOT_CLOCK_SOURCE_ERROR;
            return;
        }
        if (previous_ready && clock.msis_ready) {
            report->stage = BOOT_READY;
            return;
        }
        previous_ready = clock.msis_ready;
    }
    report->error = BOOT_CLOCK_READY_ERROR;
}

bool boot_probe_component(volatile struct boot_report *report, bool (*probe)(void),
                          uint32_t max_polls)
{
    if (report->stage != BOOT_READY || report->error != BOOT_OK) {
        return false;
    }

    report->stage = BOOT_CHECK_COMPONENT;
    for (uint32_t i = 0; i < max_polls; ++i) {
        if (probe()) {
            report->stage = BOOT_READY;
            return true;
        }
    }
    report->error = BOOT_COMPONENT_TIMEOUT;
    return false;
}
