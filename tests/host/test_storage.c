#include "nor.h"
#include "config.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct model {
    uint8_t bytes[4 * NOR_SECTOR];
    uint8_t id[3];
    uint32_t now_ms;
    uint32_t busy_until;
    unsigned int commands[256];
    size_t cut_after_bytes;
    bool wel;
    bool force_busy;
};

static void model_init(struct model *m)
{
    memset(m, 0, sizeof *m);
    memset(m->bytes, 0xff, sizeof m->bytes);
    m->id[0] = 0xef;
    m->id[1] = 0x40;
    m->id[2] = 0x18;
    m->cut_after_bytes = SIZE_MAX;
}

static bool command(void *context, uint8_t op, uint32_t address,
                    const uint8_t *tx, uint8_t *rx, size_t len)
{
    struct model *m = context;
    ++m->commands[op];
    bool busy = m->force_busy || m->now_ms < m->busy_until;
    if (op == 0x05) {
        assert(len == 1 && rx);
        rx[0] = (uint8_t)((busy ? 1u : 0u) | (m->wel ? 2u : 0u));
        return true;
    }
    if (busy) return false;
    if (op == 0x9f) {
        assert(len == 3 && rx);
        memcpy(rx, m->id, 3);
        return true;
    }
    if (op == 0x06) {
        assert(!len);
        m->wel = true;
        return true;
    }
    if (address < NOR_TEST_BASE || address >= NOR_SIZE) return false;
    size_t index = (size_t)(address - NOR_TEST_BASE);
    if (op == 0x03) {
        assert(rx && len && index + len <= sizeof m->bytes);
        memcpy(rx, m->bytes + index, len);
        return true;
    }
    if (!m->wel) return false;
    m->wel = false;
    if (op == 0x02) {
        assert(tx && len && len <= NOR_PAGE &&
               (address % NOR_PAGE) + len <= NOR_PAGE);
        assert(index + len <= sizeof m->bytes);
        for (size_t i = 0; i < len && i < m->cut_after_bytes; ++i)
            m->bytes[index + i] &= tx[i];
        m->busy_until = m->now_ms + 3;
        return true;
    }
    if (op == 0x20) {
        assert(!len && address % NOR_SECTOR == 0 &&
               index + NOR_SECTOR <= sizeof m->bytes);
        for (size_t i = 0; i < NOR_SECTOR && i < m->cut_after_bytes; ++i)
            m->bytes[index + i] = 0xff;
        m->busy_until = m->now_ms + 400;
        return true;
    }
    return false;
}

static void attached(struct model *m, struct nor *n, bool allow_write)
{
    nor_init(n, (struct nor_bus){m, command});
    assert(nor_identify(n) == NOR_OK);
    nor_set_write_authorization(n, allow_write);
}

static void device_identity(void)
{
    struct model m;
    struct nor n;
    model_init(&m);
    memset(m.id, 0xff, 3);
    nor_init(&n, (struct nor_bus){&m, command});
    assert(nor_identify(&n) == NOR_NO_DEVICE);
    nor_set_write_authorization(&n, true);
    assert(nor_erase(&n, NOR_CONFIG_A, 0) == NOR_NO_DEVICE);
    assert(m.commands[0x06] == 0);
    m.id[0] = 0xef;
    m.id[1] = 0x40;
    m.id[2] = 0x17;
    assert(nor_identify(&n) == NOR_WRONG_DEVICE);
    assert(nor_erase(&n, NOR_CONFIG_A, 0) == NOR_WRONG_DEVICE);
    assert(m.commands[0x06] == 0);
}

static void bounds(void)
{
    struct model m;
    struct nor n;
    uint8_t data[NOR_PAGE + 1] = {0};
    model_init(&m);
    attached(&m, &n, false);
    assert(nor_program(&n, NOR_CONFIG_A, data, 1, 0) == NOR_DENIED);
    assert(nor_erase(&n, NOR_CONFIG_A, 0) == NOR_DENIED);
    nor_set_write_authorization(&n, true);
    assert(nor_program(&n, NOR_TEST_BASE - 1, data, 1, 0) == NOR_RANGE);
    assert(nor_program(&n, NOR_CONFIG_A + 255, data, 2, 0) == NOR_RANGE);
    assert(nor_program(&n, NOR_CONFIG_A, data, sizeof data, 0) == NOR_RANGE);
    assert(nor_program(&n, UINT32_MAX, data, 1, 0) == NOR_RANGE);
    assert(nor_erase(&n, NOR_CONFIG_A + 1, 0) == NOR_ALIGNMENT);
    assert(nor_erase(&n, NOR_TEST_BASE - NOR_SECTOR, 0) == NOR_RANGE);
    assert(nor_erase(&n, NOR_SIZE, 0) == NOR_RANGE);
    assert(nor_read(&n, NOR_SIZE - 1, data, 2) == NOR_RANGE);
    assert(m.commands[0x06] == 0 && m.commands[0x02] == 0 && m.commands[0x20] == 0);
}

static void operations(void)
{
    struct model m;
    struct nor n;
    uint8_t original = 0x0f, later = 0xf0, readback;
    model_init(&m);
    attached(&m, &n, true);
    assert(nor_program(&n, NOR_CONFIG_A, &original, 1, 0) == NOR_OK);
    assert(nor_erase(&n, NOR_CONFIG_A, 0) == NOR_BUSY);
    m.now_ms = 3;
    assert(nor_poll(&n, m.now_ms) == NOR_OK);
    assert(nor_program(&n, NOR_CONFIG_A, &later, 1, 3) == NOR_OK);
    m.now_ms = 6;
    assert(nor_poll(&n, m.now_ms) == NOR_OK);
    assert(nor_read(&n, NOR_CONFIG_A, &readback, 1) == NOR_OK && readback == 0);
    assert(nor_erase(&n, NOR_CONFIG_A, m.now_ms) == NOR_OK);
    m.now_ms = 406;
    assert(nor_poll(&n, m.now_ms) == NOR_OK);
    assert(nor_read(&n, NOR_CONFIG_A, &readback, 1) == NOR_OK && readback == 0xff);
}

static void run_update(struct model *m, struct config_store *s,
                       const char *value, uint32_t *time_ms)
{
    assert(config_begin(s, (const uint8_t *)value, strlen(value)) == NOR_OK);
    enum nor_result r;
    do {
        m->now_ms = (*time_ms)++;
        r = config_step(s, m->now_ms);
        assert(r == NOR_BUSY || r == NOR_OK);
        assert(*time_ms < 10000);
    } while (r == NOR_BUSY);
}

static void lifecycle(void)
{
    struct model m;
    struct nor n;
    struct config_store s;
    uint32_t now = 0;
    model_init(&m);
    attached(&m, &n, true);
    assert(config_open(&s, &n) == NOR_OK && !s.valid);
    run_update(&m, &s, "one", &now);
    assert(s.valid && s.sequence == 1 && s.active_slot == 0);
    const uint8_t crc_reference[] = {0x6e, 0xf4, 0x05, 0x21};
    assert(memcmp(m.bytes + (NOR_CONFIG_A - NOR_TEST_BASE + 12u),
                  crc_reference, sizeof crc_reference) == 0);
    run_update(&m, &s, "two", &now);
    assert(s.sequence == 2 && s.active_slot == 1);
    attached(&m, &n, false);
    assert(config_open(&s, &n) == NOR_OK);
    assert(s.valid && s.sequence == 2 && s.length == 3 &&
           memcmp(s.data, "two", 3) == 0);
}

static void power_cuts(void)
{
    /* Every phase boundary is a potential reset. The flash retains bytes.
       A power cut before the commit byte must retain the previous value. */
    for (unsigned int cut = 0; cut < 430; ++cut) {
        struct model m;
        struct nor n;
        struct config_store s;
        uint32_t now = 0;
        model_init(&m);
        attached(&m, &n, true);
        assert(config_open(&s, &n) == NOR_OK);
        run_update(&m, &s, "old", &now);
        assert(config_begin(&s, (const uint8_t *)"new", 3) == NOR_OK);
        for (unsigned int i = 0; i < cut && s.phase != CONFIG_IDLE; ++i) {
            m.now_ms = now++;
            enum nor_result r = config_step(&s, m.now_ms);
            assert(r == NOR_BUSY || r == NOR_OK);
        }
        /* Power interruption cancels the in-flight operation. Already
           programmed bytes may be retained. */
        bool committed = m.bytes[NOR_CONFIG_B - NOR_TEST_BASE + 255] == 0;
        m.busy_until = 0;
        m.wel = false;
        attached(&m, &n, false);
        assert(config_open(&s, &n) == NOR_OK && s.valid);
        assert(s.length == 3 &&
               (memcmp(s.data, "old", 3) == 0 || memcmp(s.data, "new", 3) == 0));
        assert(memcmp(s.data, committed ? "new" : "old", 3) == 0);
    }
}

static void partial_operations(void)
{
    const enum config_phase phases[] = {CONFIG_ERASE, CONFIG_WRITE, CONFIG_COMMIT};
    const size_t cuts[] = {0, 1, 16, 127, 255, 4096};
    for (size_t phase_index = 0; phase_index < sizeof phases / sizeof phases[0]; ++phase_index) {
        for (size_t cut_index = 0; cut_index < sizeof cuts / sizeof cuts[0]; ++cut_index) {
            struct model m;
            struct nor n;
            struct config_store s;
            uint32_t now = 0;
            model_init(&m);
            attached(&m, &n, true);
            assert(config_open(&s, &n) == NOR_OK);
            run_update(&m, &s, "first", &now);
            run_update(&m, &s, "second", &now);
            assert(config_begin(&s, (const uint8_t *)"third", 5) == NOR_OK);
            while (s.phase != phases[phase_index]) {
                m.now_ms = now++;
                assert(config_step(&s, m.now_ms) == NOR_BUSY);
                assert(now < 5000);
            }
            m.cut_after_bytes = cuts[cut_index];
            m.now_ms = now++;
            assert(config_step(&s, m.now_ms) == NOR_BUSY);
            m.busy_until = 0;
            m.wel = false;
            attached(&m, &n, false);
            assert(config_open(&s, &n) == NOR_OK);
            bool committed = phases[phase_index] == CONFIG_COMMIT && cuts[cut_index] >= 1;
            assert(s.valid && s.sequence == (committed ? 3u : 2u) &&
                   s.length == (committed ? 5u : 6u) &&
                   memcmp(s.data, committed ? "third" : "second", s.length) == 0);
        }
    }
}

static void corruption(void)
{
    struct model m;
    struct nor n;
    struct config_store s;
    uint32_t now = 0;
    model_init(&m);
    attached(&m, &n, true);
    assert(config_open(&s, &n) == NOR_OK);
    run_update(&m, &s, "original", &now);
    run_update(&m, &s, "latest", &now);
    m.bytes[NOR_CONFIG_B - NOR_TEST_BASE + 16] ^= 0x80;
    attached(&m, &n, false);
    assert(config_open(&s, &n) == NOR_OK);
    assert(s.valid && s.length == 8 && memcmp(s.data, "original", 8) == 0);
    m.bytes[NOR_CONFIG_A - NOR_TEST_BASE + 255] = 0xff;
    assert(config_open(&s, &n) == NOR_OK && !s.valid);
}

static void timeout(void)
{
    struct model m;
    struct nor n;
    model_init(&m);
    attached(&m, &n, true);
    assert(nor_erase(&n, NOR_CONFIG_A, UINT32_MAX - 20u) == NOR_OK);
    m.force_busy = true;
    m.now_ms = 980;
    assert(nor_poll(&n, m.now_ms) == NOR_TIMEOUT);
    assert(!n.writes_enabled);
    assert(nor_erase(&n, NOR_CONFIG_B, m.now_ms) == NOR_TIMEOUT);
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } cases[] = {
        {"identity", device_identity}, {"bounds", bounds},
        {"operations", operations}, {"lifecycle", lifecycle},
        {"power_cuts", power_cuts}, {"partial", partial_operations},
        {"corruption", corruption},
        {"timeout", timeout},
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
