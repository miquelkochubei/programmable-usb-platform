#include "boot.h"
#include "clock.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEST_FLAGS UINT32_C(0x14000000) /* PINRSTF and SFTRSTF together. */

struct scenario {
    const char *name;
    const char *samples; /* MSIS ready (1), unready (0), or different source (X). */
    enum boot_stage stage;
    enum boot_error error;
    bool bad_marker;
    struct boot_report initial;
    bool probe;
    unsigned int budget;
    unsigned int present_at;
    unsigned int expected_probes;
};

static const struct scenario cases[] = {
    {"normal", "11", BOOT_READY, .error = BOOT_OK},
    {"data_missing", "", BOOT_CHECK_RAM, BOOT_DATA_ERROR, .bad_marker = true},
    {"bss_dirty", "", BOOT_CHECK_RAM, BOOT_BSS_ERROR, .initial.error = UINT32_MAX},
    {"bss_stage", "", BOOT_CHECK_RAM, BOOT_BSS_ERROR, .initial.stage = UINT32_MAX},
    {"bss_flags", "", BOOT_CHECK_RAM, BOOT_BSS_ERROR, .initial.reset_flags = UINT32_MAX},
    {"wrong_source", "X", BOOT_CHECK_CLOCK, .error = BOOT_CLOCK_SOURCE_ERROR},
    {"source_changed", "1X", BOOT_CHECK_CLOCK, .error = BOOT_CLOCK_SOURCE_ERROR},
    {"clock_unready", "00000000", BOOT_CHECK_CLOCK, .error = BOOT_CLOCK_READY_ERROR},
    {"clock_unstable", "10101010", BOOT_CHECK_CLOCK, .error = BOOT_CLOCK_READY_ERROR},
    {"clock_last_pair", "00000011", BOOT_READY, .error = BOOT_OK},
    {"component_missing", "11", BOOT_CHECK_COMPONENT, BOOT_COMPONENT_TIMEOUT,
     .probe = true, .budget = 3, .expected_probes = 3},
    {"component_last_poll", "11", BOOT_READY, BOOT_OK,
     .probe = true, .budget = 3, .present_at = 3, .expected_probes = 3},
    {"component_no_budget", "11", BOOT_CHECK_COMPONENT, BOOT_COMPONENT_TIMEOUT,
     .probe = true, .budget = 0},
    {"prior_error", "00000000", BOOT_CHECK_CLOCK, BOOT_CLOCK_READY_ERROR,
     .probe = true, .budget = 3},
};

static const struct scenario *test;
static struct boot_report report;
static unsigned int reset_reads;
static unsigned int clock_reads;
static unsigned int probe_reads;

uint32_t bsp_read_reset_flags(void)
{
    ++reset_reads;
    return TEST_FLAGS;
}

struct clock_status bsp_read_clock(void)
{
    if (report.stage != BOOT_CHECK_CLOCK || reset_reads != 1u ||
        test->samples[clock_reads] == '\0') {
        fprintf(stderr, "unexpected clock read %u\n", clock_reads + 1u);
        exit(1);
    }
    const char sample = test->samples[clock_reads++];
    return (struct clock_status){.msis_selected = sample != 'X', .msis_ready = sample != '0'};
}

static bool component_present(void)
{
    ++probe_reads;
    if (report.stage != BOOT_CHECK_COMPONENT || probe_reads > test->expected_probes) {
        fprintf(stderr, "unexpected component probe\n");
        exit(1);
    }
    return probe_reads == test->present_at;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        return 2;
    }
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        if (strcmp(argv[1], cases[i].name) == 0) {
            test = &cases[i];
            break;
        }
    }
    if (test == NULL) {
        return 2;
    }

    report = test->initial;
    boot_run(&report, test->bad_marker ? 0u : BOOT_MARKER);
    if (test->probe) {
        const bool present = boot_probe_component(&report, component_present, test->budget);
        if (present != (test->error == BOOT_OK)) {
            fprintf(stderr, "%s: unexpected probe result\n", test->name);
            return 1;
        }
    }
    if (report.stage != test->stage || report.error != test->error ||
        report.reset_flags != TEST_FLAGS || reset_reads != 1u ||
        clock_reads != strlen(test->samples) || probe_reads != test->expected_probes) {
        fprintf(stderr, "%s: stage=%" PRIu32 " error=%" PRIu32 " flags=%08" PRIx32
                " reset=%u clock=%u probes=%u\n", test->name, report.stage, report.error,
                report.reset_flags, reset_reads, clock_reads, probe_reads);
        return 1;
    }
    return 0;
}
