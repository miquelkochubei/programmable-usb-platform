#ifndef REV0_NOR_OSPI_H
#define REV0_NOR_OSPI_H
#include "nor.h"

struct nor_ospi {
    uint8_t last_id[3];
    bool ready;
};

bool nor_ospi_init(struct nor_ospi *adapter);
struct nor_bus nor_ospi_bus(struct nor_ospi *adapter);
void nor_run(void);
#endif
