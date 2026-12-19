#ifndef REV0_HID_LAB_USB_H
#define REV0_HID_LAB_USB_H

#include <stdbool.h>
#include <stdint.h>

struct hid_usb_report {
    uint32_t phase;
    uint32_t completed;
    uint32_t cancelled;
    uint32_t release_delayed;
    uint32_t send_failed;
};

extern volatile struct hid_usb_report g_hid_usb;

void hid_lab_usb_init(uint32_t now_ms, bool raw_button_down);
void hid_lab_usb_poll(uint32_t now_ms, bool raw_button_down);
bool hid_lab_usb_armed(void);

#endif
