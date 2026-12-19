#include "link.h"

static uint16_t crc16(const uint8_t *bytes, size_t length)
{
    uint16_t crc = 0xffff;
    for (size_t i = 0; i < length; ++i) {
        crc ^= (uint16_t)((uint16_t)bytes[i] << 8);
        for (unsigned int bit = 0; bit < 8; ++bit)
            crc = (uint16_t)(((uint32_t)crc << 1) ^ ((crc & 0x8000u) ? 0x1021u : 0u));
    }
    return crc;
}

size_t link_encode(uint8_t *out, size_t capacity, const struct link_frame *f)
{
    if (!out || !f || f->length > LINK_MAX_PAYLOAD ||
        capacity < (size_t)(9u + f->length) || !f->type) return 0;
    out[0] = 0xa5;
    out[1] = 0x5a;
    out[2] = LINK_VERSION;
    out[3] = f->type;
    out[4] = (uint8_t)f->sequence;
    out[5] = (uint8_t)(f->sequence >> 8);
    out[6] = f->length;
    for (size_t i = 0; i < f->length; ++i) out[7 + i] = f->payload[i];
    uint16_t crc = crc16(out + 2, 5u + f->length);
    out[7 + f->length] = (uint8_t)crc;
    out[8 + f->length] = (uint8_t)(crc >> 8);
    return 9u + f->length;
}

void link_parser_reset(struct link_parser *p)
{
    p->used = 0;
    p->expected = 0;
}

bool link_feed(struct link_parser *p, uint8_t byte, struct link_frame *out)
{
    if (!p || !out) return false;
    if (p->used == 0) {
        if (byte == 0xa5) p->buffer[p->used++] = byte;
        return false;
    }
    if (p->used == 1 && byte != 0x5a) {
        p->used = byte == 0xa5 ? 1u : 0u;
        if (p->used) p->buffer[0] = byte;
        return false;
    }
    p->buffer[p->used++] = byte;
    if (p->used == 7) {
        if (p->buffer[2] != LINK_VERSION || p->buffer[3] == 0 ||
            p->buffer[6] > LINK_MAX_PAYLOAD) {
            ++p->rejected;
            link_parser_reset(p);
            return false;
        }
        p->expected = (uint8_t)(9u + p->buffer[6]);
    }
    if (p->expected && p->used == p->expected) {
        uint16_t got = (uint16_t)((uint16_t)p->buffer[p->used - 2u] |
                                  (uint16_t)((uint16_t)p->buffer[p->used - 1u] << 8));
        if (got != crc16(p->buffer + 2, (size_t)p->used - 4u)) {
            ++p->rejected;
            link_parser_reset(p);
            return false;
        }
        out->type = p->buffer[3];
        out->sequence = (uint16_t)((uint16_t)p->buffer[4] |
                                   (uint16_t)((uint16_t)p->buffer[5] << 8));
        out->length = p->buffer[6];
        for (size_t i = 0; i < out->length; ++i) out->payload[i] = p->buffer[7 + i];
        link_parser_reset(p);
        return true;
    }
    return false;
}
