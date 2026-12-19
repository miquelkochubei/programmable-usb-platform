#ifndef REV0_USB_DIAG_H
#define REV0_USB_DIAG_H

#include "boot.h"

void usb_run(volatile struct boot_report *report);
void usb_diag_poll(const volatile struct boot_report *report);

#endif
