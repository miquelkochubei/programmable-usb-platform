#include "boot.h"
#ifdef USB_DIAG
#include "usb_diag.h"
#elif defined(IO_DIAG)
#include "io_board.h"
#endif

/* The reset handler copies one from Flash and clears the other in SRAM1. */
static volatile uint32_t data_marker = BOOT_MARKER;
volatile struct boot_report g_boot;

int main(void)
{
    boot_run(&g_boot, data_marker);
#if defined(USB_DIAG) || defined(IO_DIAG)
    if (g_boot.stage == BOOT_READY && g_boot.error == BOOT_OK) {
#ifdef USB_DIAG
        usb_run(&g_boot);
#else
        io_run();
#endif
    }
#endif
    return 0; /* Reset_Handler parks in Idle_Loop with g_boot available over SWD. */
}
