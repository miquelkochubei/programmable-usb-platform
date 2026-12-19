#include "boot.h"
#ifdef USB_DIAG
#include "usb_diag.h"
#endif

/* The reset handler copies one from Flash and clears the other in SRAM1. */
static volatile uint32_t data_marker = BOOT_MARKER;
volatile struct boot_report g_boot;

int main(void)
{
    boot_run(&g_boot, data_marker);
#ifdef USB_DIAG
    if (g_boot.stage == BOOT_READY && g_boot.error == BOOT_OK) {
        usb_run(&g_boot);
    }
#endif
    return 0; /* Reset_Handler parks in Idle_Loop with g_boot available over SWD. */
}
