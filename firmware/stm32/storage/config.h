#ifndef REV0_CONFIG_H
#define REV0_CONFIG_H
#include "nor.h"

enum { CONFIG_MAX_DATA = 224, CONFIG_FORMAT = 1 };

enum config_phase { CONFIG_IDLE, CONFIG_ERASE, CONFIG_ERASE_WAIT,
                    CONFIG_WRITE, CONFIG_WRITE_WAIT, CONFIG_VERIFY,
                    CONFIG_COMMIT, CONFIG_COMMIT_WAIT, CONFIG_CONFIRM };

struct config_store {
    struct nor *nor;
    enum config_phase phase;
    uint8_t active_slot;
    uint8_t target_slot;
    bool valid;
    uint32_t sequence;
    uint16_t length;
    uint8_t data[CONFIG_MAX_DATA];
    uint8_t pending[CONFIG_MAX_DATA];
    uint16_t pending_length;
    uint8_t page[NOR_PAGE];
};

/* Reads both proposed slots. Blank or corrupt slots yield documented defaults
   from the caller, signaled by valid=false. This never writes the flash. */
enum nor_result config_open(struct config_store *store, struct nor *nor);
enum nor_result config_begin(struct config_store *store, const uint8_t *data, size_t length);
/* Advance one bounded state per call. Repeatedly call after NOR_BUSY. */
enum nor_result config_step(struct config_store *store, uint32_t now_ms);
#endif
