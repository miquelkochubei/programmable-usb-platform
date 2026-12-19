#ifndef REV0_HID_LAB_H
#define REV0_HID_LAB_H

#include <stdbool.h>
#include <stdint.h>

enum { HID_LAB_ARM_MS = 2000, HID_LAB_CANCEL_MS = 1000,
       HID_LAB_MAX_SAMPLE_GAP_MS = 20, HID_LAB_RELEASE_WARN_MS = 100,
       HID_LAB_F13_USAGE = 0x68 };

enum hid_lab_state {
    HID_LAB_WAIT_RELEASE, HID_LAB_IDLE, HID_LAB_ARM_HOLD,
    HID_LAB_ARMED_HELD, HID_LAB_ARMED, HID_LAB_TRIGGER_HOLD,
    HID_LAB_PRESS_PENDING, HID_LAB_RELEASE_PENDING,
};

enum hid_lab_report { HID_LAB_NO_REPORT, HID_LAB_KEY_DOWN, HID_LAB_KEY_UP };

struct hid_lab_input {
    uint32_t now_ms;
    bool connected;
    bool button_down; /* Debounced active-low board button, normalized. */
    bool hid_ready;   /* The previous report completed and a new one fits. */
};

struct hid_lab {
    enum hid_lab_state state;
    uint32_t since_ms;
    uint32_t last_ms;
    uint32_t completed_events;
    uint32_t cancelled_events;
    bool sampled;
    bool release_delayed;
};

void hid_lab_init(struct hid_lab *lab);
enum hid_lab_report hid_lab_step(struct hid_lab *lab, struct hid_lab_input input);
bool hid_lab_armed(const struct hid_lab *lab);
void hid_lab_report_bytes(enum hid_lab_report report, uint8_t bytes[8]);

#endif
