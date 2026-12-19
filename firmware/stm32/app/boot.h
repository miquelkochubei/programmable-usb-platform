#ifndef USB_PLATFORM_BOOT_H
#define USB_PLATFORM_BOOT_H

/* Shared with the stackless exception handler in startup.S. */
#define BOOT_ERROR_OFFSET 4
#define BOOT_EXCEPTION_FLAG 0x80000000

#ifndef __ASSEMBLER__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BOOT_MARKER UINT32_C(0x42544F4B)
#define BOOT_CLOCK_POLL_LIMIT 8u

enum boot_stage {
    BOOT_RESET = 0,
    BOOT_CHECK_RAM = 1,
    BOOT_CHECK_CLOCK = 2,
    BOOT_READY = 3,
    BOOT_CHECK_COMPONENT = 4,
    BOOT_USB_POWER = 5,
    BOOT_USB_HSE = 6,
    BOOT_USB_FLASH = 7,
    BOOT_USB_PLL = 8,
    BOOT_USB_SYSCLK = 9,
    BOOT_USB_PHY = 10,
    BOOT_USB_STACK = 11,
};

enum boot_error {
    BOOT_OK = 0,
    BOOT_DATA_ERROR = 1,
    BOOT_BSS_ERROR = 2,
    BOOT_CLOCK_SOURCE_ERROR = 3,
    BOOT_CLOCK_READY_ERROR = 4,
    BOOT_COMPONENT_TIMEOUT = 5,
    BOOT_USB_INIT_ERROR = 6,
};

/* Keep stage and error in the original two words for SWD readers. */
struct boot_report {
    uint32_t stage;
    uint32_t error;
    uint32_t reset_flags;
};

_Static_assert(offsetof(struct boot_report, error) == BOOT_ERROR_OFFSET, "exception store offset");
_Static_assert(sizeof(struct boot_report) == 12, "SWD report size");

/* Call once after reset, with a report in .bss and a marker copied from Flash. */
void boot_run(volatile struct boot_report *report, uint32_t marker);

/* Optional after boot. Supply a non-null, non-blocking probe. */
bool boot_probe_component(volatile struct boot_report *report, bool (*probe)(void),
                          uint32_t max_polls);

#endif /* !__ASSEMBLER__ */
#endif
