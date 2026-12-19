#ifndef REV0_IO_DIAG_H
#define REV0_IO_DIAG_H

#include <stdbool.h>
#include <stdint.h>

enum {
    IO_LED_BUTTON = 1,
    IO_LED_HEARTBEAT = 2,
    IO_HISTORY = 8,
    IO_DEBOUNCE_MS = 20,
    IO_TIMER_MS = 10,
    IO_HALF_PERIOD_UPDATES = 50,
    IO_TIMEOUT_UPDATES = 3,
};

enum io_error {
    IO_OK = 0,
    IO_CLOCK_CONFIG = 1,
    IO_PIN_GUARD = 2,
    IO_TICK_CONFIG = 3,
    IO_TIMER_MISSING = 4,
    IO_TICK_MISSING = 5,
};

enum io_event {
    IO_START = 1,
    IO_ARMED = 2,
    IO_PRESS = 3,
    IO_RELEASE = 4,
    IO_FAULT = 5,
};

struct io_event_record {
    uint32_t ms;
    uint32_t kind;
    uint32_t value;
};

/* SWD-only report. Halt before inspecting. The foreground is the sole writer. */
struct io_report {
    uint32_t error;
    uint32_t ms;
    uint32_t updates;
    uint32_t presses;
    uint32_t leds;
    uint32_t next;
    uint32_t retained;
    uint32_t overwritten;
    struct io_event_record history[IO_HISTORY];
};

_Static_assert(sizeof(struct io_report) == 128, "SWD I/O report size");

struct io_state {
    uint32_t last_update_ms;
    uint32_t last_tick_updates;
    uint32_t last_toggle_updates;
    uint32_t candidate_ms;
    bool candidate_down;
    bool armed;
    bool pressed;
};

void io_start(struct io_state *state, volatile struct io_report *report,
              uint32_t ms, uint32_t updates, bool down);
void io_step(struct io_state *state, volatile struct io_report *report,
             uint32_t ms, uint32_t updates, bool down);
void io_fail(volatile struct io_report *report, enum io_error error);

#endif
