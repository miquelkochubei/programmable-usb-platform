#include "config.h"

static uint32_t slot_address(uint8_t slot)
{
    return slot ? NOR_CONFIG_B : NOR_CONFIG_A;
}

static uint16_t get16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | (uint16_t)((uint16_t)p[1] << 8));
}

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void put16(uint8_t *p, uint16_t x)
{
    p[0] = (uint8_t)x;
    p[1] = (uint8_t)(x >> 8);
}

static void put32(uint8_t *p, uint32_t x)
{
    for (unsigned int i = 0; i < 4; ++i) p[i] = (uint8_t)(x >> (8u * i));
}

static uint32_t crc32(const uint8_t *p, size_t len)
{
    uint32_t c = UINT32_MAX;
    for (size_t i = 0; i < len; ++i) {
        c ^= p[i];
        for (unsigned int bit = 0; bit < 8; ++bit)
            c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
    }
    return ~c;
}

static bool valid_page(const uint8_t *p)
{
    const uint16_t len = get16(p + 6);
    if (get32(p) != 0x31474643u || get16(p + 4) != CONFIG_FORMAT ||
        len > CONFIG_MAX_DATA || p[255] != 0) return false;
    /* CRC covers header through sequence and only the declared payload. */
    uint32_t c = crc32(p, 12);
    for (size_t i = 0; i < len; ++i) {
        c = ~c;
        c ^= p[16 + i];
        for (unsigned int bit = 0; bit < 8; ++bit)
            c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
        c = ~c;
    }
    return c == get32(p + 12);
}

/* Check a full page before committing it. */
static bool equal_page(const uint8_t *a, const uint8_t *b)
{
    for (size_t i = 0; i < NOR_PAGE; ++i) if (a[i] != b[i]) return false;
    return true;
}

static void copy_data(uint8_t *dst, const uint8_t *src, size_t length)
{
    for (size_t i = 0; i < length; ++i) dst[i] = src[i];
}

enum nor_result config_open(struct config_store *s, struct nor *n)
{
    s->nor = n;
    s->phase = CONFIG_IDLE;
    s->valid = false;
    s->length = 0;
    s->sequence = 0;
    if (nor_poll(n, 0) != NOR_OK) return n->fault == NOR_OK ? NOR_BUSY : n->fault;
    uint8_t page[NOR_PAGE];
    for (uint8_t slot = 0; slot < 2; ++slot) {
        enum nor_result r = nor_read(n, slot_address(slot), page, sizeof page);
        if (r != NOR_OK) return r;
        if (!valid_page(page)) continue;
        const uint32_t seq = get32(page + 8);
        if (!s->valid || (seq != s->sequence && (uint32_t)(seq - s->sequence) < 0x80000000u)) {
            s->valid = true;
            s->active_slot = slot;
            s->sequence = seq;
            s->length = get16(page + 6);
            copy_data(s->data, page + 16, s->length);
        }
    }
    return NOR_OK;
}

enum nor_result config_begin(struct config_store *s, const uint8_t *data, size_t length)
{
    if (!data || !length || length > CONFIG_MAX_DATA) return NOR_RANGE;
    if (s->phase != CONFIG_IDLE) return NOR_BUSY;
    if (!s->nor->identified) return NOR_NO_DEVICE;
    if (!s->nor->writes_enabled) return NOR_DENIED;
    s->target_slot = s->valid ? (uint8_t)(1u - s->active_slot) : 0;
    s->pending_length = (uint16_t)length;
    copy_data(s->pending, data, length);
    s->phase = CONFIG_ERASE;
    return NOR_OK;
}

static void prepare_page(struct config_store *s)
{
    for (size_t i = 0; i < NOR_PAGE; ++i) s->page[i] = 0xff;
    put32(s->page, 0x31474643u); /* CFG1 */
    put16(s->page + 4, CONFIG_FORMAT);
    put16(s->page + 6, s->pending_length);
    put32(s->page + 8, s->valid ? s->sequence + 1u : 1u);
    copy_data(s->page + 16, s->pending, s->pending_length);
    uint8_t crc_input[12 + CONFIG_MAX_DATA];
    copy_data(crc_input, s->page, 12);
    copy_data(crc_input + 12, s->pending, s->pending_length);
    put32(s->page + 12, crc32(crc_input, 12u + s->pending_length));
}

static enum nor_result fail(struct config_store *s, enum nor_result r)
{
    if (r != NOR_BUSY) s->phase = CONFIG_IDLE;
    return r;
}

enum nor_result config_step(struct config_store *s, uint32_t now_ms)
{
    enum nor_result r;
    uint32_t address = slot_address(s->target_slot);
    switch (s->phase) {
    case CONFIG_ERASE:
        r = nor_erase(s->nor, address, now_ms);
        if (r != NOR_OK) return fail(s, r);
        s->phase = CONFIG_ERASE_WAIT;
        return NOR_BUSY;
    case CONFIG_ERASE_WAIT:
        r = nor_poll(s->nor, now_ms);
        if (r != NOR_OK) return fail(s, r);
        prepare_page(s);
        s->phase = CONFIG_WRITE;
        return NOR_BUSY;
    case CONFIG_WRITE:
        r = nor_program(s->nor, address, s->page, NOR_PAGE, now_ms);
        if (r != NOR_OK) return fail(s, r);
        s->phase = CONFIG_WRITE_WAIT;
        return NOR_BUSY;
    case CONFIG_WRITE_WAIT:
        r = nor_poll(s->nor, now_ms);
        if (r != NOR_OK) return fail(s, r);
        s->phase = CONFIG_VERIFY;
        return NOR_BUSY;
    case CONFIG_VERIFY: {
        uint8_t readback[NOR_PAGE];
        r = nor_read(s->nor, address, readback, sizeof readback);
        if (r != NOR_OK) return fail(s, r);
        if (!equal_page(readback, s->page)) return fail(s, NOR_IO);
        s->phase = CONFIG_COMMIT;
        return NOR_BUSY;
    }
    case CONFIG_COMMIT: {
        const uint8_t marker = 0;
        r = nor_program(s->nor, address + 255u, &marker, 1, now_ms);
        if (r != NOR_OK) return fail(s, r);
        s->phase = CONFIG_COMMIT_WAIT;
        return NOR_BUSY;
    }
    case CONFIG_COMMIT_WAIT:
        r = nor_poll(s->nor, now_ms);
        if (r != NOR_OK) return fail(s, r);
        s->phase = CONFIG_CONFIRM;
        return NOR_BUSY;
    case CONFIG_CONFIRM: {
        uint8_t readback[NOR_PAGE];
        r = nor_read(s->nor, address, readback, sizeof readback);
        if (r != NOR_OK) return fail(s, r);
        if (!valid_page(readback) || get32(readback + 8) != get32(s->page + 8))
            return fail(s, NOR_IO);
        s->valid = true;
        s->active_slot = s->target_slot;
        s->sequence = get32(s->page + 8);
        s->length = s->pending_length;
        copy_data(s->data, s->pending, s->length);
        s->phase = CONFIG_IDLE;
        return NOR_OK;
    }
    case CONFIG_IDLE:
        return NOR_OK;
    }
    return NOR_IO;
}
