#include "nor.h"

static bool transfer(struct nor *n, uint8_t op, uint32_t address,
                     const uint8_t *tx, uint8_t *rx, size_t len)
{
    return n->bus.command && n->bus.command(n->bus.context, op, address, tx, rx, len);
}

void nor_init(struct nor *n, struct nor_bus bus)
{
    *n = (struct nor){.bus = bus};
}

enum nor_result nor_identify(struct nor *n)
{
    uint8_t id[3] = {0};
    n->identified = false;
    n->writes_enabled = false;
    n->pending = false;
    n->fault = NOR_OK;
    if (!transfer(n, 0x9f, 0, 0, id, sizeof id)) {
        n->fault = NOR_IO;
        return NOR_IO;
    }
    if (id[0] == 0xff && id[1] == 0xff && id[2] == 0xff) {
        n->fault = NOR_NO_DEVICE;
        return NOR_NO_DEVICE;
    }
    if (id[0] != 0xef || id[1] != 0x40 || id[2] != 0x18) {
        n->fault = NOR_WRONG_DEVICE;
        return NOR_WRONG_DEVICE;
    }
    n->identified = true;
    return NOR_OK;
}

void nor_set_write_authorization(struct nor *n, bool enabled)
{
    n->writes_enabled = enabled && n->identified && n->fault == NOR_OK;
}

static bool in_device(uint32_t address, size_t length)
{
    return address < NOR_SIZE && length && length <= NOR_SIZE - address;
}

static bool in_writable_region(uint32_t address, size_t length)
{
    return address >= NOR_TEST_BASE && in_device(address, length);
}

static enum nor_result status(struct nor *n, uint8_t *s)
{
    if (!transfer(n, 0x05, 0, 0, s, 1)) {
        n->fault = NOR_IO;
        n->writes_enabled = false;
        return NOR_IO;
    }
    return NOR_OK;
}

enum nor_result nor_poll(struct nor *n, uint32_t now_ms)
{
    if (!n->identified) return n->fault == NOR_OK ? NOR_NO_DEVICE : n->fault;
    if (n->fault != NOR_OK) return n->fault;
    uint8_t sr = 0;
    if (status(n, &sr) != NOR_OK) return NOR_IO;
    if (sr & 1u) {
        if (n->pending && (uint32_t)(now_ms - n->operation_started_ms) >= n->operation_timeout_ms) {
            n->fault = NOR_TIMEOUT;
            n->writes_enabled = false;
            return NOR_TIMEOUT;
        }
        return NOR_BUSY;
    }
    n->pending = false;
    return NOR_OK;
}

enum nor_result nor_read(struct nor *n, uint32_t address, uint8_t *out, size_t length)
{
    if (!in_device(address, length) || !out || length > NOR_PAGE) return NOR_RANGE;
    if (!n->identified || n->fault != NOR_OK) return n->identified ? n->fault : (n->fault == NOR_OK ? NOR_NO_DEVICE : n->fault);
    if (n->pending) return NOR_BUSY;
    if (!transfer(n, 0x03, address, 0, out, length)) {
        n->fault = NOR_IO;
        n->writes_enabled = false;
        return NOR_IO;
    }
    return NOR_OK;
}

static enum nor_result start_write(struct nor *n, uint8_t op, uint32_t address,
                                   const uint8_t *data, size_t length,
                                   uint32_t now_ms, uint32_t timeout_ms)
{
    if (!n->identified) return n->fault == NOR_OK ? NOR_NO_DEVICE : n->fault;
    if (n->fault != NOR_OK) return n->fault;
    if (!n->writes_enabled) return NOR_DENIED;
    if (n->pending) return NOR_BUSY;
    uint8_t sr = 0;
    if (status(n, &sr) != NOR_OK) return NOR_IO;
    if (sr & 1u) return NOR_BUSY;
    if (!transfer(n, 0x06, 0, 0, 0, 0)) {
        n->fault = NOR_IO;
        n->writes_enabled = false;
        return NOR_IO;
    }
    if (status(n, &sr) != NOR_OK) return NOR_IO;
    if (!(sr & 2u) || !transfer(n, op, address, data, 0, length)) {
        n->fault = NOR_IO;
        n->writes_enabled = false;
        return NOR_IO;
    }
    n->pending = true;
    n->operation_started_ms = now_ms;
    n->operation_timeout_ms = timeout_ms;
    return NOR_OK;
}

enum nor_result nor_program(struct nor *n, uint32_t address,
                            const uint8_t *data, size_t length, uint32_t now_ms)
{
    if (!data || !length || length > NOR_PAGE ||
        length > NOR_PAGE - (address % NOR_PAGE) ||
        !in_writable_region(address, length)) return NOR_RANGE;
    return start_write(n, 0x02, address, data, length, now_ms, 20);
}

enum nor_result nor_erase(struct nor *n, uint32_t address, uint32_t now_ms)
{
    if (address % NOR_SECTOR) return NOR_ALIGNMENT;
    if (!in_writable_region(address, NOR_SECTOR)) return NOR_RANGE;
    return start_write(n, 0x20, address, 0, 0, now_ms, 1000);
}
