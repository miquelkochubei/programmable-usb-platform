#ifndef REV0_LINK_H
#define REV0_LINK_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { LINK_MAX_PAYLOAD = 32, LINK_MAX_FRAME = 9 + LINK_MAX_PAYLOAD,
       LINK_VERSION = 1, LINK_PING = 1, LINK_PONG = 2, LINK_ERROR = 3 };
struct link_frame {
    uint8_t type;
    uint16_t sequence;
    uint8_t length;
    uint8_t payload[LINK_MAX_PAYLOAD];
};
struct link_parser {
    uint8_t buffer[LINK_MAX_FRAME];
    uint8_t used;
    uint8_t expected;
    uint32_t rejected;
};

size_t link_encode(uint8_t *out, size_t capacity, const struct link_frame *frame);
bool link_feed(struct link_parser *parser, uint8_t byte, struct link_frame *out);
void link_parser_reset(struct link_parser *parser);
#endif
