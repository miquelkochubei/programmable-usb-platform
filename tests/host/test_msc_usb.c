/* Exercise the actual MSC class with an in-memory USB device controller. */
#include "tusb.h"
#include "device/dcd.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

enum { CTRL_OUT = 0, CTRL_IN = 0x80, BULK_OUT = 1, BULK_IN = 0x81 };
struct transfer { uint8_t *data; uint16_t size; bool queued; };
static struct transfer ep[256];
static uint16_t packet[256];
static bool stalled[256];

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
    assert(dcd_edpt_xfer(port, CTRL_IN, NULL, 0, false));
}
void dcd_remote_wakeup(uint8_t port) { (void)port; abort(); }
void dcd_sof_enable(uint8_t port, bool enabled) { assert(port == 0 && !enabled); }
void dcd_edpt_close_all(uint8_t port) { assert(port == 0); }
void dcd_edpt_stall(uint8_t port, uint8_t address)
{ assert(port == 0); stalled[address] = true; }
void dcd_edpt_clear_stall(uint8_t port, uint8_t address)
{ assert(port == 0); stalled[address] = false; }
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
    setup(0x80, 6, (uint16_t)(type * 256u + index), 0, (uint16_t)length);
    while (ep[CTRL_IN].queued) {
        uint16_t n = ep[CTRL_IN].size;
        assert(n > 0 && n <= length && n <= 64);
        memcpy(out, ep[CTRL_IN].data, n);
        out += n; length -= n;
        complete(CTRL_IN, n);
    }
    assert(length == 0 && ep[CTRL_OUT].size == 0);
    complete(CTRL_OUT, 0);
}

static void enumerate(tusb_speed_t speed)
{
    memset(ep, 0, sizeof ep); memset(packet, 0, sizeof packet);
    memset(stalled, 0, sizeof stalled);
    dcd_event_bus_reset(0, speed, true);
    tud_task();
    uint8_t d[18], q[10], c[32], other[32];
    descriptor(1, 0, d, sizeof d);
    assert(d[8] == 0xFE && d[9] == 0xCA && d[10] == 4 && d[11] == 0x40);
    setup(0, 5, 7, 0, 0);
    descriptor(6, 0, q, sizeof q);
    assert(q[0] == 10 && q[1] == 6);
    descriptor(2, 0, c, sizeof c);
    descriptor(7, 0, other, sizeof other);
    assert(c[4] == 1 && c[14] == TUSB_CLASS_MSC && c[15] == MSC_SUBCLASS_SCSI);
    assert(c[16] == MSC_PROTOCOL_BOT && c[20] == 1 && c[27] == 0x81);
    assert(c[22] + 256 * c[23] == (speed == TUSB_SPEED_HIGH ? 512 : 64));
    assert(other[1] == 7 && other[22] + 256 * other[23] ==
           (speed == TUSB_SPEED_HIGH ? 64 : 512));
    setup(0, 9, 1, 0, 0);
    assert(tud_mounted() && packet[BULK_OUT] && packet[BULK_IN]);
    assert(ep[BULK_OUT].queued && ep[BULK_OUT].size == sizeof(msc_cbw_t));
}

static void read_sector(uint32_t lba, uint8_t out[512])
{
    msc_cbw_t cbw = {.signature = MSC_CBW_SIGNATURE, .tag = lba + 1u,
                     .total_bytes = 512, .dir = 0x80, .cmd_len = 10};
    cbw.command[0] = SCSI_CMD_READ_10;
    cbw.command[2] = (uint8_t)(lba >> 24);
    cbw.command[3] = (uint8_t)(lba >> 16);
    cbw.command[4] = (uint8_t)(lba >> 8);
    cbw.command[5] = (uint8_t)lba;
    cbw.command[8] = 1;
    assert(ep[BULK_OUT].queued && ep[BULK_OUT].size == sizeof cbw);
    memcpy(ep[BULK_OUT].data, &cbw, sizeof cbw);
    complete(BULK_OUT, sizeof cbw);
    size_t offset = 0;
    while (offset < 512) {
        assert(ep[BULK_IN].queued && ep[BULK_IN].size <= 512);
        uint16_t n = ep[BULK_IN].size;
        assert(offset + n <= 512);
        memcpy(out + offset, ep[BULK_IN].data, n);
        offset += n;
        complete(BULK_IN, n);
    }
    assert(ep[BULK_IN].queued && ep[BULK_IN].size == sizeof(msc_csw_t));
    msc_csw_t csw;
    memcpy(&csw, ep[BULK_IN].data, sizeof csw);
    assert(csw.signature == MSC_CSW_SIGNATURE && csw.tag == cbw.tag &&
           csw.status == MSC_CSW_STATUS_PASSED && csw.data_residue == 0);
    complete(BULK_IN, sizeof csw);
}

static void check_write_protection(void)
{
    msc_cbw_t mode = {.signature = MSC_CBW_SIGNATURE, .tag = 0xB00Bu,
                      .total_bytes = 4, .dir = 0x80, .cmd_len = 6};
    mode.command[0] = SCSI_CMD_MODE_SENSE_6;
    mode.command[4] = 4;
    assert(ep[BULK_OUT].queued && ep[BULK_OUT].size == sizeof mode);
    memcpy(ep[BULK_OUT].data, &mode, sizeof mode);
    complete(BULK_OUT, sizeof mode);
    assert(ep[BULK_IN].queued && ep[BULK_IN].size == 4);
    assert((ep[BULK_IN].data[2] & 0x80u) != 0); /* WP bit */
    complete(BULK_IN, 4);
    assert(ep[BULK_IN].queued && ep[BULK_IN].size == sizeof(msc_csw_t));
    msc_csw_t csw;
    memcpy(&csw, ep[BULK_IN].data, sizeof csw);
    assert(csw.tag == mode.tag && csw.status == MSC_CSW_STATUS_PASSED);
    complete(BULK_IN, sizeof csw);

    msc_cbw_t write = {.signature = MSC_CBW_SIGNATURE, .tag = 0xC00Cu,
                       .total_bytes = 512, .dir = 0, .cmd_len = 10};
    write.command[0] = SCSI_CMD_WRITE_10;
    write.command[5] = 4; write.command[8] = 1;
    assert(ep[BULK_OUT].queued && ep[BULK_OUT].size == sizeof write);
    memcpy(ep[BULK_OUT].data, &write, sizeof write);
    complete(BULK_OUT, sizeof write);
    assert(stalled[BULK_OUT] && ep[BULK_IN].queued &&
           ep[BULK_IN].size == sizeof(msc_csw_t));
    memcpy(&csw, ep[BULK_IN].data, sizeof csw);
    assert(csw.tag == write.tag && csw.status == MSC_CSW_STATUS_FAILED &&
           csw.data_residue == 512);
    complete(BULK_IN, sizeof csw);
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--dump") == 0) {
        uint8_t block[512];
        for (uint32_t lba = 0; lba < 128; ++lba) {
            assert(tud_msc_read10_cb(0, lba, 0, block, sizeof block) == sizeof block);
            assert(fwrite(block, 1, sizeof block, stdout) == sizeof block);
        }
        return 0;
    }
    assert(argc == 1);
    const tusb_rhport_init_t port = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_HIGH};
    assert(tusb_rhport_init(0, &port));
    for (unsigned int pass = 0; pass < 2; ++pass) {
        enumerate(pass ? TUSB_SPEED_HIGH : TUSB_SPEED_FULL);
        uint32_t count = 0; uint16_t size = 0;
        tud_msc_capacity_cb(0, &count, &size);
        assert(count == 128 && size == 512 && !tud_msc_is_writable_cb(0));
        assert(tud_msc_test_unit_ready_cb(0) && !tud_msc_test_unit_ready_cb(1));
        uint8_t boot[512], fat[512], fat2[512], root[512], file[512], again[512];
        read_sector(0, boot); read_sector(1, fat); read_sector(2, fat2);
        read_sector(3, root); read_sector(4, file);
        assert(boot[510] == 0x55 && boot[511] == 0xAA && boot[11] == 0 && boot[12] == 2);
        assert(memcmp(fat, fat2, 512) == 0 && fat[0] == 0xF8 && fat[3] == 0xFF);
        assert(memcmp(root + 32, "README  TXT", 11) == 0 && root[43] == 0x21);
        assert(memcmp(file, "REV0 READ-ONLY USB LAB\r\n",
                      sizeof("REV0 READ-ONLY USB LAB\r\n") - 1u) == 0);
        assert(tud_msc_write10_cb(0, 4, 0, file, 512) == TUD_MSC_RET_ERROR);
        read_sector(4, again);
        assert(memcmp(file, again, 512) == 0);
        assert(tud_msc_read10_cb(0, 128, 0, again, 512) == TUD_MSC_RET_ERROR);
        assert(tud_msc_read10_cb(0, 4, 0, again, 0) == TUD_MSC_RET_ERROR);
        assert(tud_msc_read10_cb(0, 4, 500, again, 13) == TUD_MSC_RET_ERROR);
        check_write_protection();
    }
    puts("FS + HS: MSC FAT12 READ10 and immutable write path passed");
    return 0;
}
