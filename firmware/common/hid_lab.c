#include "hid_lab.h"

void hid_lab_init(struct hid_lab *lab)
{
    *lab = (struct hid_lab){.state = HID_LAB_WAIT_RELEASE};
}

bool hid_lab_armed(const struct hid_lab *lab)
{
    return lab->state == HID_LAB_ARMED_HELD || lab->state == HID_LAB_ARMED ||
           lab->state == HID_LAB_TRIGGER_HOLD ||
           lab->state == HID_LAB_PRESS_PENDING ||
           lab->state == HID_LAB_RELEASE_PENDING;
}

enum hid_lab_report hid_lab_step(struct hid_lab *lab, struct hid_lab_input input)
{
    if (!input.connected) {
        hid_lab_init(lab);
        return HID_LAB_NO_REPORT;
    }
    if (lab->sampled && (uint32_t)(input.now_ms - lab->last_ms) > HID_LAB_MAX_SAMPLE_GAP_MS &&
        lab->state != HID_LAB_RELEASE_PENDING) {
        if (hid_lab_armed(lab)) ++lab->cancelled_events;
        lab->state = HID_LAB_WAIT_RELEASE;
    }
    lab->last_ms = input.now_ms;
    lab->sampled = true;

    switch (lab->state) {
    case HID_LAB_WAIT_RELEASE:
        if (!input.button_down) lab->state = HID_LAB_IDLE;
        break;
    case HID_LAB_IDLE:
        if (input.button_down) {
            lab->state = HID_LAB_ARM_HOLD;
            lab->since_ms = input.now_ms;
        }
        break;
    case HID_LAB_ARM_HOLD:
        if (!input.button_down) lab->state = HID_LAB_IDLE;
        else if ((uint32_t)(input.now_ms - lab->since_ms) >= HID_LAB_ARM_MS)
            lab->state = HID_LAB_ARMED_HELD;
        break;
    case HID_LAB_ARMED_HELD:
        if (!input.button_down) lab->state = HID_LAB_ARMED;
        break;
    case HID_LAB_ARMED:
        if (input.button_down) {
            lab->state = HID_LAB_TRIGGER_HOLD;
            lab->since_ms = input.now_ms;
        }
        break;
    case HID_LAB_TRIGGER_HOLD:
        if (!input.button_down) lab->state = HID_LAB_PRESS_PENDING;
        else if ((uint32_t)(input.now_ms - lab->since_ms) >= HID_LAB_CANCEL_MS) {
            lab->state = HID_LAB_WAIT_RELEASE;
            ++lab->cancelled_events;
        }
        break;
    case HID_LAB_PRESS_PENDING:
        if (input.button_down) {
            lab->state = HID_LAB_WAIT_RELEASE;
            ++lab->cancelled_events;
        } else if (input.hid_ready) {
            lab->state = HID_LAB_RELEASE_PENDING;
            lab->since_ms = input.now_ms;
            return HID_LAB_KEY_DOWN;
        }
        break;
    case HID_LAB_RELEASE_PENDING:
        if ((uint32_t)(input.now_ms - lab->since_ms) >= HID_LAB_RELEASE_WARN_MS)
            lab->release_delayed = true;
        if (input.hid_ready) {
            lab->state = HID_LAB_WAIT_RELEASE;
            ++lab->completed_events;
            return HID_LAB_KEY_UP;
        }
        break;
    }
    return HID_LAB_NO_REPORT;
}

void hid_lab_report_bytes(enum hid_lab_report report, uint8_t bytes[8])
{
    for (unsigned int i = 0; i < 8; ++i) bytes[i] = 0;
    if (report == HID_LAB_KEY_DOWN) bytes[2] = HID_LAB_F13_USAGE;
}
