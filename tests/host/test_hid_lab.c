#include "hid_lab.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static enum hid_lab_report sample(struct hid_lab *lab, uint32_t t,
                                  bool connected, bool down, bool ready)
{
    return hid_lab_step(lab, (struct hid_lab_input){t, connected, down, ready});
}

static uint32_t arm(struct hid_lab *lab, uint32_t start)
{
    assert(sample(lab, start, true, false, false) == HID_LAB_NO_REPORT);
    assert(sample(lab, start + 10u, true, true, false) == HID_LAB_NO_REPORT);
    for (uint32_t elapsed = 10; elapsed <= HID_LAB_ARM_MS; elapsed += 10)
        assert(sample(lab, start + 10u + elapsed, true, true, false) == HID_LAB_NO_REPORT);
    assert(hid_lab_armed(lab));
    uint32_t end = start + 10u + HID_LAB_ARM_MS;
    assert(sample(lab, end + 10u, true, false, false) == HID_LAB_NO_REPORT);
    return end + 10u;
}

static void normal(void)
{
    struct hid_lab lab;
    hid_lab_init(&lab);
    /* A button held through enumeration must first be released. */
    assert(sample(&lab, 0, true, true, true) == HID_LAB_NO_REPORT);
    assert(sample(&lab, 10, true, false, true) == HID_LAB_NO_REPORT);
    uint32_t t = arm(&lab, 20);
    assert(sample(&lab, t + 10u, true, true, true) == HID_LAB_NO_REPORT);
    assert(sample(&lab, t + 20u, true, false, false) == HID_LAB_NO_REPORT);
    assert(sample(&lab, t + 30u, true, false, false) == HID_LAB_NO_REPORT);
    assert(sample(&lab, t + 40u, true, false, true) == HID_LAB_KEY_DOWN);
    uint8_t bytes[8];
    hid_lab_report_bytes(HID_LAB_KEY_DOWN, bytes);
    const uint8_t press[8] = {0, 0, 0x68, 0, 0, 0, 0, 0};
    assert(memcmp(bytes, press, 8) == 0);
    assert(sample(&lab, t + 50u, true, false, false) == HID_LAB_NO_REPORT);
    assert(sample(&lab, t + 60u, true, false, true) == HID_LAB_KEY_UP);
    hid_lab_report_bytes(HID_LAB_KEY_UP, bytes);
    const uint8_t release[8] = {0};
    assert(memcmp(bytes, release, 8) == 0);
    assert(lab.completed_events == 1 && !hid_lab_armed(&lab));
    assert(sample(&lab, t + 70u, true, true, true) == HID_LAB_NO_REPORT);
    assert(sample(&lab, t + 80u, true, false, true) == HID_LAB_NO_REPORT);
    assert(lab.completed_events == 1);
}

static void cancel(void)
{
    struct hid_lab lab;
    hid_lab_init(&lab);
    uint32_t t = arm(&lab, 0);
    assert(sample(&lab, t + 10u, true, true, true) == HID_LAB_NO_REPORT);
    for (uint32_t elapsed = 20; elapsed <= HID_LAB_CANCEL_MS + 10u; elapsed += 10)
        assert(sample(&lab, t + elapsed, true, true, true) == HID_LAB_NO_REPORT);
    assert(!hid_lab_armed(&lab) && lab.cancelled_events == 1);
    assert(sample(&lab, t + HID_LAB_CANCEL_MS + 20u, true, false, true) == HID_LAB_NO_REPORT);
    /* A second press may cancel an event queued behind USB backpressure. */
    t = arm(&lab, t + HID_LAB_CANCEL_MS + 30u);
    assert(sample(&lab, t + 10u, true, true, false) == HID_LAB_NO_REPORT);
    assert(sample(&lab, t + 20u, true, false, false) == HID_LAB_NO_REPORT);
    assert(sample(&lab, t + 30u, true, true, true) == HID_LAB_NO_REPORT);
    assert(lab.cancelled_events == 2 && lab.completed_events == 0);
}

static void delayed_release(void)
{
    struct hid_lab lab;
    hid_lab_init(&lab);
    uint32_t t = arm(&lab, 0);
    assert(sample(&lab, t + 10u, true, true, false) == HID_LAB_NO_REPORT);
    assert(sample(&lab, t + 20u, true, false, true) == HID_LAB_NO_REPORT);
    assert(sample(&lab, t + 30u, true, false, true) == HID_LAB_KEY_DOWN);
    for (uint32_t elapsed = 40; elapsed <= 140; elapsed += 10)
        assert(sample(&lab, t + elapsed, true, false, false) == HID_LAB_NO_REPORT);
    assert(lab.release_delayed && lab.completed_events == 0);
    assert(sample(&lab, t + 150u, true, true, true) == HID_LAB_KEY_UP);
    assert(lab.completed_events == 1 && lab.release_delayed);
}

static void disconnect(void)
{
    struct hid_lab lab;
    hid_lab_init(&lab);
    uint32_t t = arm(&lab, 0);
    assert(sample(&lab, t + 10u, true, true, true) == HID_LAB_NO_REPORT);
    assert(sample(&lab, t + 20u, true, false, true) == HID_LAB_NO_REPORT);
    assert(sample(&lab, t + 30u, true, false, true) == HID_LAB_KEY_DOWN);
    assert(sample(&lab, t + 40u, false, true, false) == HID_LAB_NO_REPORT);
    assert(sample(&lab, t + 50u, true, true, true) == HID_LAB_NO_REPORT);
    assert(sample(&lab, t + 60u, true, false, true) == HID_LAB_NO_REPORT);
    assert(!hid_lab_armed(&lab) && lab.completed_events == 0);
    /* An unobserved sample gap cancels arming, without synthesizing a key. */
    assert(sample(&lab, t + 70u, true, true, true) == HID_LAB_NO_REPORT);
    assert(sample(&lab, t + 200u, true, true, true) == HID_LAB_NO_REPORT);
    assert(sample(&lab, t + 210u, true, false, true) == HID_LAB_NO_REPORT);
    assert(!hid_lab_armed(&lab));
}

static void wrap(void)
{
    struct hid_lab lab;
    hid_lab_init(&lab);
    uint32_t t = arm(&lab, UINT32_MAX - 100u);
    assert(hid_lab_armed(&lab));
    assert(sample(&lab, t + 10u, true, true, false) == HID_LAB_NO_REPORT);
    assert(sample(&lab, t + 20u, true, false, true) == HID_LAB_NO_REPORT);
    assert(sample(&lab, t + 30u, true, false, true) == HID_LAB_KEY_DOWN);
    assert(sample(&lab, t + 40u, true, false, true) == HID_LAB_KEY_UP);
    assert(lab.completed_events == 1);
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } cases[] = {
        {"normal", normal}, {"cancel", cancel}, {"delayed_release", delayed_release},
        {"disconnect", disconnect}, {"wrap", wrap},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        if (argc == 2 && strcmp(argv[1], cases[i].name) == 0) {
            cases[i].run();
            puts(cases[i].name);
            return 0;
        }
    }
    return 2;
}
