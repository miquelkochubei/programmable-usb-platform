/* Deterministic input traces. One normal TIM1 update every ten SysTicks. */
#include "io_diag.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static struct io_state state;
static struct io_report report;
static uint32_t tick, updates, divider;

static void start(uint32_t ms, uint32_t timer, bool down)
{
    tick = ms;
    updates = timer;
    divider = 0;
    io_start(&state, &report, tick, updates, down);
    assert(report.error == IO_OK && !report.leds && !report.presses);
    assert(report.retained == 1 && report.history[0].kind == IO_START);
}

static void advance(unsigned int duration, bool down)
{
    for (unsigned int i = 0; i < duration; ++i) {
        if (++divider == 10) {
            ++updates;
            divider = 0;
        }
        io_step(&state, &report, ++tick, updates, down);
        assert(report.error == IO_OK);
    }
}

static void bounce(void)
{
    start(0, 0, false);
    advance(20, false);
    assert(state.armed);
    advance(4, true);
    advance(3, false);
    advance(20, true); /* First down sample at 28, last at 47. */
    assert(!report.presses && !report.leds);
    advance(1, true);
    assert(report.presses == 1 && report.leds == IO_LED_BUTTON);
    assert(report.history[2].kind == IO_PRESS && report.history[2].ms == 48);
    advance(200, true);
    advance(19, false);
    advance(40, true);
    assert(report.presses == 1 && report.leds == IO_LED_BUTTON);
    advance(21, false);
    assert(!report.leds && report.history[3].kind == IO_RELEASE);
    advance(21, true);
    assert(report.presses == 2);
}

static void held_at_reset(void)
{
    start(0, 0, true);
    advance(1500, true);
    advance(10, false);
    advance(50, true);
    assert(!state.armed && report.presses == 0);
    advance(21, false);
    advance(21, true);
    assert(report.presses == 1);
    start(0, 0, true);
    advance(50, true);
    assert(report.presses == 0 && !state.armed);
}

static void rollover(void)
{
    start(UINT32_MAX - 30u, UINT32_MAX - 3u, false);
    advance(20, false);
    advance(21, true);
    assert(report.ms == 10 && report.updates == 0 && report.presses == 1);
    advance(458, true);
    assert(report.leds == IO_LED_BUTTON);
    advance(1, true);
    assert(report.leds == (IO_LED_HEARTBEAT | IO_LED_BUTTON));
    advance(500, false);
    assert(report.leds == 0 && report.presses == 1);
}

static void sampling_gap(void)
{
    start(0, 0, false);
    advance(20, false);
    advance(2, true);
    tick += 23;
    updates += 2;
    divider = 5;
    io_step(&state, &report, tick, updates, true);
    for (unsigned int i = 0; i < 50; ++i) {
        io_step(&state, &report, tick, updates, true);
    }
    advance(19, true);
    assert(!report.presses);
    advance(1, true);
    assert(report.presses == 1);
}

static void missing_timer(void)
{
    start(UINT32_MAX - 10u, 0, false);
    for (int i = 0; i < 29; ++i) {
        io_step(&state, &report, ++tick, 0, false);
    }
    assert(report.error == IO_OK);
    io_step(&state, &report, ++tick, 0, false);
    assert(report.error == IO_TIMER_MISSING && !report.leds);
    io_fail(&report, IO_PIN_GUARD);
    io_step(&state, &report, tick + 1u, 1, true);
    assert(report.error == IO_TIMER_MISSING && report.retained == 3);
    assert(report.history[2].kind == IO_FAULT && report.history[2].value == IO_TIMER_MISSING);
}

static void missing_tick(void)
{
    start(0, UINT32_MAX - 51u, false);
    advance(500, false);
    assert(report.leds == IO_LED_HEARTBEAT);
    io_step(&state, &report, tick, ++updates, false);
    io_step(&state, &report, tick, ++updates, false);
    assert(report.error == IO_OK);
    io_step(&state, &report, tick, ++updates, false);
    assert(report.error == IO_TICK_MISSING && report.leds == 0);
}

static void history(void)
{
    start(0, 0, false);
    advance(20, false);
    for (uint32_t i = 1; i <= 10; ++i) {
        advance(21, true);
        advance(21, false);
    }
    assert(report.presses == 10 && report.retained == IO_HISTORY);
    assert(report.next == 6 && report.overwritten == 14);
    for (uint32_t i = 0; i < IO_HISTORY; ++i) {
        const struct io_event_record e = report.history[(report.next + i) % IO_HISTORY];
        assert(e.kind == (i % 2u ? IO_RELEASE : IO_PRESS));
        assert(e.value == 7u + i / 2u);
    }
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } cases[] = {
        {"bounce", bounce}, {"held_at_reset", held_at_reset}, {"rollover", rollover},
        {"sampling_gap", sampling_gap}, {"missing_timer", missing_timer},
        {"missing_tick", missing_tick}, {"history", history},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        if (argc == 2 && strcmp(argv[1], cases[i].name) == 0) {
            cases[i].run();
            puts(cases[i].name);
            return 0;
        }
    }
    return 2;
}
