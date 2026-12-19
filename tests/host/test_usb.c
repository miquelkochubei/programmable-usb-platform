/* Real TinyUSB device and CDC code, with in-memory transfers in place of DWC2. */
#include "usb_diag.h"
#include "tusb.h"
#include "device/dcd.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

enum { CTRL_OUT = 0, CTRL_IN = 0x80, BULK_OUT = 2, BULK_IN = 0x82 };
struct transfer {
    uint8_t *data;
    uint16_t size;
    bool queued;
};
static struct transfer ep[256];
static uint16_t packet[256];
static const struct boot_report report = {BOOT_READY, BOOT_OK, 0x0C000000};

uint32_t tusb_time_millis_api(void) { return 0; }
bool dcd_init(uint8_t port, const tusb_rhport_init_t *cfg)
{
    return port == 0 && cfg->role == TUSB_ROLE_DEVICE && cfg->speed == TUSB_SPEED_HIGH;
}
void dcd_int_enable(uint8_t port) { assert(port == 0); }
void dcd_int_disable(uint8_t port) { assert(port == 0); }
void dcd_int_handler(uint8_t port) { (void)port; abort(); }
void dcd_set_address(uint8_t port, uint8_t addr)
{
    assert(addr == 7);
    dcd_edpt_xfer(port, CTRL_IN, NULL, 0, false);
}
void dcd_remote_wakeup(uint8_t port) { (void)port; abort(); }
void dcd_sof_enable(uint8_t port, bool en) { assert(port == 0 && !en); }
void dcd_edpt_close_all(uint8_t port) { assert(port == 0); }
void dcd_edpt_stall(uint8_t port, uint8_t addr) { (void)port; (void)addr; abort(); }
void dcd_edpt_clear_stall(uint8_t port, uint8_t addr) { (void)port; (void)addr; abort(); }
bool dcd_edpt_iso_alloc(uint8_t port, uint8_t addr, uint16_t size)
{
    (void)port; (void)addr; (void)size;
    abort();
}
bool dcd_edpt_iso_activate(uint8_t port, const tusb_desc_endpoint_t *desc)
{
    (void)port; (void)desc;
    abort();
}
bool dcd_edpt_open(uint8_t port, const tusb_desc_endpoint_t *desc)
{
    assert(port == 0 && packet[desc->bEndpointAddress] == 0);
    packet[desc->bEndpointAddress] = tu_edpt_packet_size(desc);
    return true;
}
bool dcd_edpt_xfer(uint8_t port, uint8_t addr, uint8_t *data, uint16_t size, bool isr)
{
    (void)isr;
    assert(port == 0 && !ep[addr].queued);
    ep[addr] = (struct transfer){data, size, true};
    return true;
}

static void complete(uint8_t addr, uint16_t count)
{
    assert(ep[addr].queued && count <= ep[addr].size);
    ep[addr].queued = false;
    dcd_event_xfer_complete(0, addr, count, XFER_RESULT_SUCCESS, true);
    tud_task();
    usb_diag_poll(&report);
}

static void setup(uint8_t type, uint8_t op, uint16_t value, uint16_t index, uint16_t length)
{
    const tusb_control_request_t req = {
        .bmRequestType = type, .bRequest = op, .wValue = value, .wIndex = index, .wLength = length,
    };
    dcd_event_setup_received(0, (const uint8_t *)&req, true);
    tud_task();
    usb_diag_poll(&report);
    if (!length) {
        assert(ep[CTRL_IN].size == 0);
        complete(CTRL_IN, 0);
    }
}

static void descriptor(uint8_t type, uint8_t index, uint8_t *out, size_t length)
{
    setup(0x80, 6, (uint16_t)(type * 256u + index), type == 3 && index ? 0x0409 : 0, 255);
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

static void check_config(uint8_t type, uint16_t mps)
{
    uint8_t c[75];
    descriptor(type, 0, c, sizeof(c));
    /* Check the bytes a host receives independently of the descriptor macros. */
    const uint8_t header[] = {
        9, type, 75, 0, 2, 1, 0, 0x80, 50,
        8, 11, 0, 2, 2, 2, 0, 0, 9, 4, 0, 0, 1, 2, 2, 0, 0,
        5, 0x24, 0, 0x20, 1, 5, 0x24, 1, 0, 1, 4, 0x24, 2, 6, 5, 0x24, 6, 0, 1,
        7, 5, 0x81, 3, 8, 0, 1, 9, 4, 1, 0, 2, 10, 0, 0, 0,
    };
    assert(memcmp(c, header, sizeof(header)) == 0);
    for (size_t offset = sizeof(header); offset < sizeof(c); offset += 7) {
        const uint8_t addr = offset == sizeof(header) ? BULK_OUT : BULK_IN;
        assert(c[offset] == 7 && c[offset + 1] == 5 && c[offset + 2] == addr);
        assert(c[offset + 3] == 2 && c[offset + 6] == 0);
        assert(c[offset + 4] + 256 * c[offset + 5] == mps);
    }
}

static void enumerate(tusb_speed_t speed)
{
    memset(ep, 0, sizeof(ep));
    memset(packet, 0, sizeof(packet));
    dcd_event_bus_reset(0, speed, true);
    tud_task();
    usb_diag_poll(&report);
    assert(!tud_mounted() && !tud_cdc_connected());
    uint8_t device[18], qualifier[10], lang[4], product[28], manufacturer[26];
    descriptor(1, 0, device, sizeof(device));
    const uint8_t prefix[] = {18, 1, 0, 2, 0xEF, 2, 1, 64};
    assert(memcmp(prefix, device, sizeof(prefix)) == 0);
    assert(device[8] + 256 * device[9] == REV0_VID);
    assert(device[10] + 256 * device[11] == REV0_PID);
    assert(device[14] == 1 && device[15] == 2 && device[16] == 0 && device[17] == 1);
    setup(0, 5, 7, 0, 0);
    descriptor(6, 0, qualifier, sizeof(qualifier));
    assert(qualifier[0] == 10 && qualifier[1] == 6 && qualifier[8] == 1 && !qualifier[9]);
    assert(memcmp(qualifier + 2, device + 2, 6) == 0);
    descriptor(3, 0, lang, sizeof(lang));
    assert(memcmp(lang, "\x04\x03\x09\x04", 4) == 0);
    descriptor(3, 1, manufacturer, sizeof(manufacturer));
    descriptor(3, 2, product, sizeof(product));
    assert(product[0] == sizeof(product) && product[1] == 3);
    for (size_t i = 0; i < sizeof("REV0 usb-diag") - 1; ++i) {
        assert(product[2 + 2*i] == "REV0 usb-diag"[i] && product[3 + 2*i] == 0);
    }
    assert(!tud_descriptor_configuration_cb(1) && !tud_descriptor_other_speed_configuration_cb(1));
    assert(!tud_descriptor_string_cb(3, 0x0409));
    const uint16_t mps = speed == TUSB_SPEED_HIGH ? 512 : 64;
    check_config(2, mps);
    check_config(7, speed == TUSB_SPEED_HIGH ? 64 : 512);
    setup(0, 9, 1, 0, 0);
    assert(tud_mounted() && !tud_cdc_connected());
    assert(packet[0x81] == 8 && packet[BULK_OUT] == mps && packet[BULK_IN] == mps);
    /* Exercise the line coding exchange a serial driver can make on open. */
    const uint8_t coding[] = {0x80, 0x25, 0, 0, 0, 0, 8}; /* 9600, 8N1 */
    setup(0x21, 0x20, 0, 0, sizeof(coding));
    assert(ep[CTRL_OUT].queued && ep[CTRL_OUT].size == sizeof(coding));
    memcpy(ep[CTRL_OUT].data, coding, sizeof(coding));
    complete(CTRL_OUT, sizeof(coding));
    complete(CTRL_IN, 0);
    setup(0xA1, 0x21, 0, 0, sizeof(coding));
    assert(ep[CTRL_IN].queued && ep[CTRL_IN].size == sizeof(coding));
    assert(memcmp(ep[CTRL_IN].data, coding, sizeof(coding)) == 0);
    complete(CTRL_IN, sizeof(coding));
    complete(CTRL_OUT, 0);
    setup(0x21, 0x22, 3, 0, 0); /* CDC SET_CONTROL_LINE_STATE, DTR + RTS. */
    assert(tud_cdc_connected());
}

static void send_out(const char *text)
{
    size_t length = strlen(text);
    assert(ep[BULK_OUT].queued && length <= ep[BULK_OUT].size);
    memcpy(ep[BULK_OUT].data, text, length);
    complete(BULK_OUT, (uint16_t)length);
}

static void expect_reply(void)
{
    const char expected[] = "REV0 usb-diag " REV0_VERSION " AB12CD34 00000003 00000000 0C000000\n";
    assert(ep[BULK_IN].queued && ep[BULK_IN].size == sizeof(expected) - 1);
    assert(memcmp(ep[BULK_IN].data, expected, sizeof(expected) - 1) == 0);
    complete(BULK_IN, ep[BULK_IN].size);
}

static uint32_t next_random(uint32_t *state)
{
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

static void malformed_campaign(void)
{
    uint32_t state = 0xC0DEC0DEu;
    uint8_t input[1024];
    for (unsigned int trial = 0; trial < 200; ++trial) {
        const size_t length = next_random(&state) % sizeof input;
        for (size_t i = 0; i < length; ++i) {
            uint8_t value = (uint8_t)(next_random(&state) & 0x7Fu);
            input[i] = value == 'S' ? 'X' : value; /* No accidental STATUS request. */
        }
        size_t offset = 0;
        while (offset < length) {
            assert(ep[BULK_OUT].queued);
            size_t chunk = 1u + next_random(&state) % 97u;
            if (chunk > ep[BULK_OUT].size) chunk = ep[BULK_OUT].size;
            if (chunk > length - offset) chunk = length - offset;
            memcpy(ep[BULK_OUT].data, input + offset, chunk);
            complete(BULK_OUT, (uint16_t)chunk);
            offset += chunk;
        }
        assert(!ep[BULK_IN].queued);
        send_out("\nSTATUS AB12CD34\n"); /* Discard partial line, then check recovery. */
        expect_reply();
        assert(!ep[BULK_IN].queued);
    }
}

int main(int argc, char **argv)
{
    const tusb_rhport_init_t port = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_HIGH};
    assert(tusb_rhport_init(0, &port));
    if (argc == 2 && strcmp(argv[1], "--respond") == 0) {
        /* Feed the native CDC path from the pseudo-terminal integration test. */
        char request[64] = {0};
        enumerate(TUSB_SPEED_HIGH);
        assert(fread(request, 1, sizeof(request) - 1, stdin) > 0);
        send_out(request);
        assert(ep[BULK_IN].queued);
        fwrite(ep[BULK_IN].data, 1, ep[BULK_IN].size, stdout);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--mutate") == 0) {
        for (int pass = 0; pass < 2; ++pass) {
            enumerate(pass ? TUSB_SPEED_HIGH : TUSB_SPEED_FULL);
            malformed_campaign();
        }
        puts("FS + HS: 400 seeded malformed CDC streams recovered to a valid STATUS reply");
        return 0;
    }
    assert(argc == 1);
    for (int pass = 0; pass < 2; ++pass) {
        enumerate(pass ? TUSB_SPEED_HIGH : TUSB_SPEED_FULL);
        send_out("STATUS BADTOKEN\nSTATUS AB12CD345\nJUNK\nSTATUS AB");
        assert(!ep[BULK_IN].queued);
        send_out("12CD34\n");
        expect_reply();
        send_out("STATUS AB12");
        setup(0x21, 0x22, 0, 0, 0);
        assert(!tud_cdc_connected());
        setup(0x21, 0x22, 1, 0, 0);
        send_out("CD34\nSTATUS AB12CD34\nSTATUS AB12CD34\n");
        expect_reply();
        expect_reply();
        assert(!ep[BULK_IN].queued);
        send_out("STATUS AB12");
    }
    puts("FS + HS: descriptors, control transfers, CDC framing, DTR and bus reset passed");
    return 0;
}
