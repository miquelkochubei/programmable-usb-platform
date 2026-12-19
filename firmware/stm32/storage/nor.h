#ifndef REV0_NOR_H
#define REV0_NOR_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* W25Q128JV: 16 MiB, 256-byte pages, 4096-byte sectors. */
enum { NOR_SIZE = 16u * 1024u * 1024u, NOR_PAGE = 256u,
       NOR_SECTOR = 4096u, NOR_TEST_BASE = NOR_SIZE - 4u * NOR_SECTOR,
       NOR_CONFIG_A = NOR_SIZE - 2u * NOR_SECTOR,
       NOR_CONFIG_B = NOR_SIZE - NOR_SECTOR };

enum nor_result { NOR_OK, NOR_BUSY, NOR_NO_DEVICE, NOR_WRONG_DEVICE,
                  NOR_RANGE, NOR_ALIGNMENT, NOR_IO, NOR_TIMEOUT, NOR_DENIED };

/* One command per call. The adapter completes the bus transfer before returning.
   0x9f and 0x05 read, 0x03 reads an address, 0x06 has no data, 0x02
   programs 1..256 bytes, 0x20 erases one 4 KiB sector. */
struct nor_bus {
    void *context;
    bool (*command)(void *context, uint8_t opcode, uint32_t address,
                    const uint8_t *tx, uint8_t *rx, size_t length);
};

struct nor {
    struct nor_bus bus;
    enum nor_result fault;
    uint32_t operation_started_ms;
    uint32_t operation_timeout_ms;
    bool identified;
    bool writes_enabled;
    bool pending;
};

void nor_init(struct nor *nor, struct nor_bus bus);
enum nor_result nor_identify(struct nor *nor);
/* Authorization applies only to the proposed final four sectors. It must be
   granted explicitly after verifying the actual device and region. */
void nor_set_write_authorization(struct nor *nor, bool enabled);
enum nor_result nor_read(struct nor *nor, uint32_t address, uint8_t *out, size_t length);
enum nor_result nor_program(struct nor *nor, uint32_t address,
                            const uint8_t *data, size_t length, uint32_t now_ms);
enum nor_result nor_erase(struct nor *nor, uint32_t address, uint32_t now_ms);
enum nor_result nor_poll(struct nor *nor, uint32_t now_ms);
#endif
