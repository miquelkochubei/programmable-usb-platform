#include "io_diag.h"

static void record(volatile struct io_report *r, enum io_event event, uint32_t value)
{
    r->history[r->next] = (struct io_event_record){r->ms, event, value};
    r->next = (r->next + 1u) % IO_HISTORY;
    if (r->retained < IO_HISTORY) {
        ++r->retained;
    } else if (r->overwritten != UINT32_MAX) {
        ++r->overwritten;
    }
}

void io_start(struct io_state *s, volatile struct io_report *r,
              uint32_t ms, uint32_t updates, bool down)
{
    s->last_update_ms = ms;
    s->last_tick_updates = updates;
    s->last_toggle_updates = updates;
    s->candidate_ms = ms;
    s->candidate_down = down;
    s->armed = false;
    s->pressed = false;
    r->error = IO_OK;
    r->ms = ms;
    r->updates = updates;
    r->presses = 0;
    r->leds = 0;
    r->next = 0;
    r->retained = 0;
    r->overwritten = 0;
    record(r, IO_START, down ? 1u : 0u);
}

void io_fail(volatile struct io_report *r, enum io_error error)
{
    if (r->error == IO_OK && error != IO_OK) {
        r->leds = 0;
        r->error = error;
        record(r, IO_FAULT, error);
    }
}

static void sample(struct io_state *s, volatile struct io_report *r, bool down, uint32_t gap)
{
    /* A gap is not evidence that a candidate remained stable. */
    if (gap > 2u || down != s->candidate_down) {
        s->candidate_down = down;
        s->candidate_ms = r->ms;
        return;
    }
    if (r->ms - s->candidate_ms < IO_DEBOUNCE_MS) {
        return;
    }

    if (!s->armed) {
        /* A switch held during reset must first be released. */
        if (!down) {
            s->armed = true;
            record(r, IO_ARMED, 0);
        }
    } else if (s->pressed != down) {
        s->pressed = down;
        if (down) {
            ++r->presses;
            r->leds |= IO_LED_BUTTON;
        } else {
            r->leds &= ~(uint32_t)IO_LED_BUTTON;
        }
        record(r, down ? IO_PRESS : IO_RELEASE, r->presses);
    }
}

void io_step(struct io_state *s, volatile struct io_report *r,
             uint32_t ms, uint32_t updates, bool down)
{
    if (r->error != IO_OK) {
        return;
    }
    const uint32_t gap = ms - r->ms;
    if (gap) {
        s->last_tick_updates = updates;
    }
    if (r->updates != updates) {
        s->last_update_ms = ms;
    }
    r->ms = ms;
    r->updates = updates;

    /* Either interrupt stream can report a stall in the other. */
    if (ms - s->last_update_ms >= IO_TIMEOUT_UPDATES * IO_TIMER_MS) {
        io_fail(r, IO_TIMER_MISSING);
        return;
    }
    if (updates - s->last_tick_updates >= IO_TIMEOUT_UPDATES) {
        io_fail(r, IO_TICK_MISSING);
        return;
    }
    if (gap) {
        sample(s, r, down, gap);
    }

    const uint32_t periods = (updates - s->last_toggle_updates) / IO_HALF_PERIOD_UPDATES;
    s->last_toggle_updates += periods * IO_HALF_PERIOD_UPDATES;
    if (periods & 1u) {
        r->leds ^= IO_LED_HEARTBEAT;
    }
}
