#include "boot.h"
#if defined(USB_DIAG) || defined(HID_LAB_IMAGE) || defined(COMPOSITE_LAB_IMAGE) || defined(MSC_LAB_IMAGE)
#include "usb_diag.h"
#elif defined(IO_DIAG)
#include "io_board.h"
#elif defined(NOR_DIAG)
#include "nor_ospi.h"
#endif

/* The reset handler copies one from Flash and clears the other in SRAM1. */
static volatile uint32_t data_marker = BOOT_MARKER;
volatile struct boot_report g_boot;

int main(void)
{
    boot_run(&g_boot, data_marker);
#if defined(USB_DIAG) || defined(HID_LAB_IMAGE) || defined(COMPOSITE_LAB_IMAGE) || defined(MSC_LAB_IMAGE) || defined(IO_DIAG) || defined(NOR_DIAG)
    if (g_boot.stage == BOOT_READY && g_boot.error == BOOT_OK) {
#if defined(USB_DIAG) || defined(HID_LAB_IMAGE) || defined(COMPOSITE_LAB_IMAGE) || defined(MSC_LAB_IMAGE)
        usb_run(&g_boot);
#elif defined(IO_DIAG)
        io_run();
#else
        nor_run();
#endif
    }
#endif
    return 0; /* Reset_Handler parks in Idle_Loop with g_boot available over SWD. */
}
