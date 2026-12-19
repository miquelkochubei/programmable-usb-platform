#ifndef USB_PLATFORM_CLOCK_H
#define USB_PLATFORM_CLOCK_H

#include <stdbool.h>
#include <stdint.h>

struct clock_status {
    bool msis_selected;
    bool msis_ready;
};

uint32_t bsp_read_reset_flags(void);
struct clock_status bsp_read_clock(void);

#endif
