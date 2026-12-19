/* The real TinyUSB HID class over an in-memory device controller. */
#include "hid_lab_usb.h"
#ifdef COMPOSITE_LAB_IMAGE
#include "usb_diag.h"
#endif
#include "tusb.h"
#include "device/dcd.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef COMPOSITE_LAB_IMAGE
enum { CTRL_OUT = 0, CTRL_IN = 0x80, HID_IN = 0x83, BULK_OUT = 0x02, BULK_IN = 0x82 };
static volatile struct boot_report boot_report = {.stage = 3, .reset_flags = 0x0C000000};
#else
enum { CTRL_OUT = 0, CTRL_IN = 0x80, HID_IN = 0x81 };
#endif
struct transfer { uint8_t *data; uint16_t size; bool queued; };
static struct transfer ep[256];
static uint16_t packet[256];

uint32_t tusb_time_millis_api(void) { return 0; }
bool dcd_init(uint8_t port, const tusb_rhport_init_t *cfg)
{
    return port == 0 && cfg->role == TUSB_ROLE_DEVICE && cfg->speed == TUSB_SPEED_HIGH;
}
void dcd_int_enable(uint8_t port) { assert(port == 0); }
void dcd_int_disable(uint8_t port) { assert(port == 0); }
void dcd_int_handler(uint8_t port) { (void)port; abort(); }
void dcd_set_address(uint8_t port, uint8_t address)
{
    assert(port == 0 && address == 7);
    dcd_edpt_xfer(port, CTRL_IN, NULL, 0, false);
}
void dcd_remote_wakeup(uint8_t port) { (void)port; abort(); }
void dcd_sof_enable(uint8_t port, bool enabled) { assert(port == 0 && !enabled); }
void dcd_edpt_close_all(uint8_t port) { assert(port == 0); }
void dcd_edpt_stall(uint8_t port, uint8_t address)
{ (void)port; (void)address; abort(); }
void dcd_edpt_clear_stall(uint8_t port, uint8_t address)
{ (void)port; (void)address; abort(); }
bool dcd_edpt_iso_alloc(uint8_t port, uint8_t address, uint16_t size)
{ (void)port; (void)address; (void)size; abort(); }
bool dcd_edpt_iso_activate(uint8_t port, const tusb_desc_endpoint_t *desc)
{ (void)port; (void)desc; abort(); }
bool dcd_edpt_open(uint8_t port, const tusb_desc_endpoint_t *desc)
{
    assert(port == 0 && packet[desc->bEndpointAddress] == 0);
    packet[desc->bEndpointAddress] = tu_edpt_packet_size(desc);
    return true;
}
bool dcd_edpt_xfer(uint8_t port, uint8_t address, uint8_t *data, uint16_t size, bool isr)
{
    (void)isr;
    assert(port == 0 && !ep[address].queued);
    ep[address] = (struct transfer){data, size, true};
    return true;
}

static void complete(uint8_t address, uint16_t count)
{
    assert(ep[address].queued && count <= ep[address].size);
    ep[address].queued = false;
    dcd_event_xfer_complete(0, address, count, XFER_RESULT_SUCCESS, true);
    tud_task();
}

static void setup(uint8_t type, uint8_t op, uint16_t value, uint16_t index,
                  uint16_t length)
{
    const tusb_control_request_t request = {
        .bmRequestType = type, .bRequest = op, .wValue = value,
        .wIndex = index, .wLength = length,
    };
    dcd_event_setup_received(0, (const uint8_t *)&request, true);
    tud_task();
    if (!length) {
        assert(ep[CTRL_IN].queued && ep[CTRL_IN].size == 0);
        complete(CTRL_IN, 0);
    }
}

static void descriptor(uint8_t type, uint8_t index, uint8_t *out, size_t length)
{
    setup(0x80, 6, (uint16_t)(type * 256u + index),
          type == 3 && index ? 0x0409 : 0, (uint16_t)length);
    while (ep[CTRL_IN].queued) {
        uint16_t n = ep[CTRL_IN].size;
        assert(n > 0 && n <= length && n <= 64);
        memcpy(out, ep[CTRL_IN].data, n);
        out += n;
        length -= n;
        complete(CTRL_IN, n);
    }
    assert(length == 0 && ep[CTRL_OUT].size == 0);
    complete(CTRL_OUT, 0);
}

static void enumerate(tusb_speed_t speed)
{
    memset(ep, 0, sizeof ep);
    memset(packet, 0, sizeof packet);
    dcd_event_bus_reset(0, speed, true);
    tud_task();
    uint8_t d[18], q[10];
#ifdef COMPOSITE_LAB_IMAGE
    uint8_t c[100], other[100];
#else
    uint8_t c[34], other[34];
#endif
    descriptor(1, 0, d, sizeof d);
#ifdef COMPOSITE_LAB_IMAGE
    assert(d[4] == 0xEF && d[5] == 2 && d[6] == 1);
    assert(d[12] == 0x10 && d[13] == 0 && d[14] == 1 && d[15] == 2 && d[16] == 0);
#else
    assert(d[4] == 0);
#endif
    assert(d[8] + 256 * d[9] == REV0_VID);
    assert(d[10] + 256 * d[11] == REV0_PID && d[17] == 1);
    setup(0, 5, 7, 0, 0);
    descriptor(6, 0, q, sizeof q);
    assert(q[0] == 10 && q[1] == 6 && q[8] == 1);
    const uint16_t *label = tud_descriptor_string_cb(2, 0x0409);
    assert(label);
    uint8_t product[40];
    const size_t product_length = label[0] & 0xFFu;
    assert(product_length <= sizeof product);
    descriptor(3, 2, product, product_length);
#ifdef COMPOSITE_MATCH_CDC_IDENTITY
    const char *expected_product = "REV0 usb-diag";
#elif defined(COMPOSITE_LAB_IMAGE)
    const char *expected_product = "REV0 composite-lab";
#else
    const char *expected_product = "REV0 hid-lab";
#endif
    assert(product_length == 2u * (strlen(expected_product) + 1u));
    for (size_t i = 0; i < strlen(expected_product); ++i) {
        assert(product[2u + 2u * i] == (uint8_t)expected_product[i]);
        assert(product[3u + 2u * i] == 0);
    }
    descriptor(2, 0, c, sizeof c);
    descriptor(7, 0, other, sizeof other);
    assert(c[0] == 9 && c[1] == 2 && c[2] == sizeof c);
#ifdef COMPOSITE_LAB_IMAGE
    assert(c[4] == 3 && c[9] == 8 && c[10] == 11);
    assert(c[17] == 9 && c[18] == 4 && c[19] == 0 && c[22] == 2);
    assert(c[61] == 7 && c[63] == BULK_OUT && c[68] == 7 && c[70] == BULK_IN);
    assert(c[65] + 256 * c[66] == (speed == TUSB_SPEED_HIGH ? 512 : 64));
    assert(c[72] + 256 * c[73] == (speed == TUSB_SPEED_HIGH ? 512 : 64));
    assert(c[75] == 9 && c[76] == 4 && c[77] == 2 && c[80] == 3 && c[81] == 1 && c[82] == 1);
    assert(c[84] == 9 && c[85] == 0x21 && c[90] == 0x22);
    assert(c[93] == 7 && c[94] == 5 && c[95] == HID_IN && c[96] == 3);
    assert(c[97] == 8 && c[98] == 0 && c[99] == (speed == TUSB_SPEED_HIGH ? 4 : 10));
    assert(other[1] == 7 && other[99] == (speed == TUSB_SPEED_HIGH ? 10 : 4));
    assert(d[4] == 0xEF && packet[BULK_OUT] == 0);
#else
    assert(c[2] == 34 && c[4] == 1);
    assert(c[9] == 9 && c[10] == 4 && c[14] == 3 && c[15] == 1 && c[16] == 1);
    assert(c[18] == 9 && c[19] == 0x21 && c[24] == 0x22);
    assert(c[27] == 7 && c[28] == 5 && c[29] == HID_IN && c[30] == 3);
    assert(c[31] == 8 && c[32] == 0 && c[33] == (speed == TUSB_SPEED_HIGH ? 4 : 10));
    assert(other[1] == 7 && other[33] == (speed == TUSB_SPEED_HIGH ? 10 : 4));
#endif
    const uint8_t *report = tud_hid_descriptor_report_cb(0);
    assert(report && !tud_hid_descriptor_report_cb(1));
#ifdef COMPOSITE_LAB_IMAGE
    assert(c[91] + 256 * c[92] > 50);
#else
    assert(c[25] + 256 * c[26] > 50);
#endif
    assert(report[0] == 0x05 && report[1] == 1);
    uint8_t current[8] = {1};
    assert(tud_hid_get_report_cb(0, 0, HID_REPORT_TYPE_INPUT, current, 8) == 8);
    const uint8_t empty[8] = {0};
    assert(memcmp(current, empty, 8) == 0);
    setup(0, 9, 1, 0, 0);
    assert(tud_mounted() && tud_hid_ready() && packet[HID_IN] == 8);
#ifdef COMPOSITE_LAB_IMAGE
    assert(packet[0x81] == 8 && packet[BULK_OUT] == (speed == TUSB_SPEED_HIGH ? 512 : 64));
    assert(packet[BULK_IN] == packet[BULK_OUT]);
    setup(0x21, 0x22, 1, 0, 0); /* DTR; the CDC endpoint is usable. */
    assert(tud_cdc_connected());
    const char request[] = "STATUS AB12CD34\n";
    assert(ep[BULK_OUT].queued && ep[BULK_OUT].size >= sizeof request - 1);
    memcpy(ep[BULK_OUT].data, request, sizeof request - 1);
    complete(BULK_OUT, sizeof request - 1);
    usb_diag_poll(&boot_report);
    const char expected[] = "REV0 comp-lab " REV0_VERSION " AB12CD34 00000003 00000000 0C000000\n";
    assert(ep[BULK_IN].queued && ep[BULK_IN].size == sizeof expected - 1);
    assert(memcmp(ep[BULK_IN].data, expected, sizeof expected - 1) == 0);
    complete(BULK_IN, ep[BULK_IN].size);
#endif
}

static void send_one_event(void)
{
    hid_lab_usb_init(0, true);
    for (uint32_t t = 0; t <= 40; t += 10)
        hid_lab_usb_poll(t, t == 0); /* Held at connect, then released. */
    for (uint32_t t = 50; t <= 2100; t += 10)
        hid_lab_usb_poll(t, true); /* Local arm hold. */
    assert(hid_lab_usb_armed() && !ep[HID_IN].queued);
    for (uint32_t t = 2110; t <= 2130; t += 10)
        hid_lab_usb_poll(t, false);
    for (uint32_t t = 2140; t <= 2170; t += 10)
        hid_lab_usb_poll(t, true);
    for (uint32_t t = 2180; t <= 2220; t += 10)
        hid_lab_usb_poll(t, false);
    assert(ep[HID_IN].queued && ep[HID_IN].size == 8);
    const uint8_t press[8] = {0, 0, 0x68, 0, 0, 0, 0, 0};
    assert(memcmp(ep[HID_IN].data, press, 8) == 0);
    complete(HID_IN, 8);
    hid_lab_usb_poll(2230, false);
    assert(ep[HID_IN].queued && ep[HID_IN].size == 8);
    const uint8_t release[8] = {0};
    assert(memcmp(ep[HID_IN].data, release, 8) == 0);
    complete(HID_IN, 8);
    hid_lab_usb_poll(2240, false);
    assert(g_hid_usb.completed == 1 && !hid_lab_usb_armed());
    for (uint32_t t = 2250; t <= 2350; t += 10)
        hid_lab_usb_poll(t, false);
    assert(!ep[HID_IN].queued && g_hid_usb.completed == 1);
}

int main(void)
{
    const tusb_rhport_init_t port = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_HIGH};
    assert(tusb_rhport_init(0, &port));
    for (unsigned int pass = 0; pass < 2; ++pass) {
        enumerate(pass ? TUSB_SPEED_HIGH : TUSB_SPEED_FULL);
        send_one_event();
    }
    puts("FS + HS: HID descriptor, delayed activation, F13 press/release passed");
    return 0;
}
