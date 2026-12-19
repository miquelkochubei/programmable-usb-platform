#include "tusb.h"

/* 64 KiB FAT12 fixture. Every sector is synthesized from constants in Flash.
   The volume is never backed by the external NOR. */
enum { BLOCK_SIZE = 512, BLOCK_COUNT = 128, DATA_START = 4 };
static const char readme[] =
    "REV0 READ-ONLY USB LAB\r\n"
    "Synthetic fixture; no device data or external NOR is exposed.\r\n"
    "Use an isolated host and record the file hash and write result.\r\n";

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
    put16(p, (uint16_t)v);
    put16(p + 2, (uint16_t)(v >> 16));
}

static void sector(uint32_t lba, uint8_t out[BLOCK_SIZE])
{
    memset(out, 0, BLOCK_SIZE);
    if (lba == 0) {
        out[0] = 0xEB; out[1] = 0x3C; out[2] = 0x90;
        memcpy(out + 3, "REV0LAB ", 8);
        put16(out + 11, BLOCK_SIZE);
        out[13] = 1;                 /* one sector per cluster */
        put16(out + 14, 1);         /* reserved boot sector */
        out[16] = 2;                /* two FATs */
        put16(out + 17, 16);        /* one root-directory sector */
        put16(out + 19, BLOCK_COUNT);
        out[21] = 0xF8;
        put16(out + 22, 1);         /* one sector per FAT */
        put16(out + 24, 1); out[26] = 1;
        out[36] = 0x80; out[38] = 0x29;
        put32(out + 39, 0x52455630u);
        memcpy(out + 43, "REV0LAB    ", 11);
        memcpy(out + 54, "FAT12   ", 8);
        out[510] = 0x55; out[511] = 0xAA;
    } else if (lba == 1 || lba == 2) {
        out[0] = 0xF8; out[1] = 0xFF; out[2] = 0xFF;
        out[3] = 0xFF; out[4] = 0x0F; /* cluster 2: end of chain */
    } else if (lba == 3) {
        memcpy(out, "REV0LAB    ", 11);
        out[11] = 0x08; /* volume label */
        memcpy(out + 32, "README  TXT", 11);
        out[43] = 0x21; /* read-only, archive */
        put16(out + 32 + 26, 2);
        put32(out + 32 + 28, sizeof(readme) - 1u);
    } else if (lba == DATA_START) {
        memcpy(out, readme, sizeof(readme) - 1u);
    }
}

void tud_msc_inquiry_cb(uint8_t lun, uint8_t vendor_id[8],
                        uint8_t product_id[16], uint8_t product_rev[4])
{
    (void)lun;
    memcpy(vendor_id, "REV0LAB ", 8);
    memcpy(product_id, "SYNTHETIC DISK  ", 16);
    memcpy(product_rev, "0001", 4);
}

bool tud_msc_test_unit_ready_cb(uint8_t lun) { return lun == 0; }

void tud_msc_capacity_cb(uint8_t lun, uint32_t *count, uint16_t *size)
{
    *count = lun == 0 ? BLOCK_COUNT : 0;
    *size = BLOCK_SIZE;
}

bool tud_msc_is_writable_cb(uint8_t lun)
{
    (void)lun;
    return false;
}

int32_t tud_msc_read10_cb(uint8_t lun, uint32_t lba, uint32_t offset,
                          void *buffer, uint32_t bufsize)
{
    if (lun != 0 || lba >= BLOCK_COUNT || bufsize == 0 || offset > BLOCK_SIZE ||
        bufsize > BLOCK_SIZE - offset) return TUD_MSC_RET_ERROR;
    uint8_t data[BLOCK_SIZE];
    sector(lba, data);
    memcpy(buffer, data + offset, bufsize);
    return (int32_t)bufsize;
}

int32_t tud_msc_write10_cb(uint8_t lun, uint32_t lba, uint32_t offset,
                           uint8_t *buffer, uint32_t bufsize)
{
    (void)lun; (void)lba; (void)offset; (void)buffer; (void)bufsize;
    return TUD_MSC_RET_ERROR;
}

int32_t tud_msc_scsi_cb(uint8_t lun, const uint8_t command[16],
                        void *buffer, uint16_t bufsize)
{
    (void)command; (void)buffer; (void)bufsize;
    (void)tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0);
    return TUD_MSC_RET_ERROR;
}
