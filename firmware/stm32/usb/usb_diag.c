#include "usb_diag.h"
#include "tusb.h"

/* One outstanding request. The host supplies a fresh eight-digit hex token. */
#define REQUEST "STATUS "
#ifdef COMPOSITE_LAB_IMAGE
#define PREFIX "REV0 comp-lab " REV0_VERSION " "
#else
#define PREFIX "REV0 usb-diag " REV0_VERSION " "
#endif
enum {
    TOKEN_LEN = 8,
    REQUEST_LEN = sizeof(REQUEST) - 1 + TOKEN_LEN,
    REPLY_LEN = sizeof(PREFIX) - 1 + TOKEN_LEN + 3 * 9 + 1,
};
_Static_assert(REPLY_LEN < 64, "fit a single short packet at both speeds");
static char request[REQUEST_LEN];
static size_t used;

static void respond(const volatile struct boot_report *report)
{
    static const char hex[] = "0123456789ABCDEF";
    if (used != REQUEST_LEN || memcmp(request, REQUEST, sizeof(REQUEST) - 1) != 0) {
        return;
    }
    char reply[REPLY_LEN] = PREFIX;
    size_t pos = sizeof(PREFIX) - 1;
    for (size_t i = sizeof(REQUEST) - 1; i < REQUEST_LEN; ++i) {
        const char c = request[i];
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'))) {
            return;
        }
        reply[pos++] = c;
    }
    const uint32_t fields[] = {report->stage, report->error, report->reset_flags};
    for (size_t i = 0; i < TU_ARRAY_SIZE(fields); ++i) {
        reply[pos++] = ' ';
        for (unsigned int digit = 8; digit > 0; --digit) {
            reply[pos++] = hex[(fields[i] >> ((digit - 1u) * 4u)) & 15u];
        }
    }
    reply[pos] = '\n';
    tud_cdc_write(reply, sizeof(reply));
    tud_cdc_write_flush();
}

void usb_diag_poll(const volatile struct boot_report *report)
{
    if (!tud_cdc_connected()) {
        used = 0;
        return;
    }
    /* Leave queued input intact when the host stops draining replies. */
    while (tud_cdc_write_available() >= REPLY_LEN) {
        const int32_t c = tud_cdc_read_char();
        if (c < 0) {
            break;
        }
        if (c == '\n') {
            respond(report);
            used = 0;
        } else if (used < REQUEST_LEN) {
            request[used++] = (char)c;
        } else {
            used = REQUEST_LEN + 1; /* Discard the entire overlong line through LF. */
        }
    }
}
