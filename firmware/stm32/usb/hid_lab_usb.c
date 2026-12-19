#include "hid_lab_usb.h"
#include "hid_lab.h"
#include "tusb.h"

volatile struct hid_usb_report g_hid_usb;
static struct hid_lab lab;
static bool raw_previous;
static bool filtered_down;
static uint32_t raw_since_ms;

void hid_lab_usb_init(uint32_t now_ms, bool raw_button_down)
{
    hid_lab_init(&lab);
    raw_previous = raw_button_down;
    filtered_down = raw_button_down;
    raw_since_ms = now_ms;
    g_hid_usb = (struct hid_usb_report){0};
}

bool hid_lab_usb_armed(void)
{
    return hid_lab_armed(&lab);
}

void hid_lab_usb_poll(uint32_t now_ms, bool raw_button_down)
{
    if (raw_button_down != raw_previous) {
        raw_previous = raw_button_down;
        raw_since_ms = now_ms;
    }
    if ((uint32_t)(now_ms - raw_since_ms) >= 20u) filtered_down = raw_previous;

    struct hid_lab before = lab;
    enum hid_lab_report action = hid_lab_step(&lab, (struct hid_lab_input){
        .now_ms = now_ms, .connected = tud_ready(),
        .button_down = filtered_down, .hid_ready = tud_hid_ready(),
    });
    if (action != HID_LAB_NO_REPORT) {
        uint8_t bytes[8];
        hid_lab_report_bytes(action, bytes);
        if (!tud_hid_report(0, bytes, sizeof bytes)) {
            lab = before; /* Keep the pending report, especially key-up. */
            ++g_hid_usb.send_failed;
        }
    }
    g_hid_usb.phase = (uint32_t)lab.state;
    g_hid_usb.completed = lab.completed_events;
    g_hid_usb.cancelled = lab.cancelled_events;
    g_hid_usb.release_delayed = lab.release_delayed;
}
