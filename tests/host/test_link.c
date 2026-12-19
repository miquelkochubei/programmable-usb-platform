#include "esp_manager.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static struct link_frame ping(uint16_t seq)
{
    return (struct link_frame){.type = LINK_PING, .sequence = seq};
}

static size_t pong(uint16_t seq, uint8_t *bytes)
{
    struct link_frame f = {.type = LINK_PONG, .sequence = seq, .length = 4,
                           .payload = {0, LINK_VERSION, 0, 1}};
    return link_encode(bytes, LINK_MAX_FRAME, &f);
}

static void parser(void)
{
    struct link_parser p = {0};
    struct link_frame result = {0}, request = ping(0x1234);
    uint8_t bytes[LINK_MAX_FRAME];
    size_t len = link_encode(bytes, sizeof bytes, &request);
    assert(len == 9);
    assert(!link_encode(bytes, 8, &request));
    assert(!link_feed(&p, 0, &result));
    assert(!link_feed(&p, 0xa5, &result));
    assert(!link_feed(&p, 0xa5, &result));
    for (size_t i = 1; i < len - 1; ++i) assert(!link_feed(&p, bytes[i], &result));
    assert(link_feed(&p, bytes[len - 1], &result));
    assert(result.type == LINK_PING && result.sequence == 0x1234 && !result.length);
    assert(!p.used && !p.rejected);
}

static void invalid_frames(void)
{
    struct link_parser p = {0};
    struct link_frame result = {0};
    uint8_t bytes[LINK_MAX_FRAME];
    size_t len = pong(7, bytes);
    bytes[5] ^= 0x20;
    for (size_t i = 0; i < len; ++i) assert(!link_feed(&p, bytes[i], &result));
    assert(p.rejected == 1);
    len = pong(7, bytes);
    bytes[6] = LINK_MAX_PAYLOAD + 1;
    for (size_t i = 0; i < 7; ++i) assert(!link_feed(&p, bytes[i], &result));
    assert(p.rejected == 2);
    len = pong(7, bytes);
    for (size_t i = 0; i < len - 1; ++i) assert(!link_feed(&p, bytes[i], &result));
    assert(link_feed(&p, bytes[len - 1], &result));
    assert(result.sequence == 7);
}

static void supply_and_reply(void)
{
    struct esp_manager m;
    uint8_t bytes[LINK_MAX_FRAME];
    esp_manager_init(&m);
    esp_manager_start(&m, 100);
    assert(m.state == ESP_POWER_WAIT && m.power_enable && !m.reset_release);
    esp_manager_step(&m, 100, false);
    esp_manager_step(&m, 101, true);
    assert(m.state == ESP_RESET_WAIT && !m.reset_release);
    esp_manager_step(&m, 102, true);
    assert(m.state == ESP_REPLY_WAIT && m.reset_release);
    size_t len = esp_manager_take_request(&m, bytes, sizeof bytes);
    assert(len == 9 && !esp_manager_take_request(&m, bytes, sizeof bytes));
    struct link_parser p = {0};
    struct link_frame request;
    for (size_t i = 0; i < len; ++i)
        if (link_feed(&p, bytes[i], &request)) assert(request.type == LINK_PING);
    len = pong(m.sequence, bytes);
    for (size_t i = 0; i < len - 1; ++i) esp_manager_receive(&m, bytes[i]);
    assert(m.state == ESP_REPLY_WAIT);
    esp_manager_receive(&m, bytes[len - 1]);
    assert(m.state == ESP_READY && m.power_enable);
    esp_manager_stop(&m);
    assert(m.state == ESP_OFF && !m.power_enable && !m.reset_release);
}

static void reset_and_stale(void)
{
    struct esp_manager m;
    uint8_t bytes[LINK_MAX_FRAME];
    esp_manager_init(&m);
    esp_manager_start(&m, 0);
    esp_manager_step(&m, 0, true);
    esp_manager_step(&m, 1, true);
    uint16_t old_seq = m.sequence;
    esp_manager_peer_reset(&m, 5);
    assert(!m.reset_release && m.state == ESP_RESET_WAIT);
    esp_manager_step(&m, 6, true);
    assert(m.sequence != old_seq);
    size_t len = pong(old_seq, bytes);
    for (size_t i = 0; i < len; ++i) esp_manager_receive(&m, bytes[i]);
    assert(m.state == ESP_REPLY_WAIT && m.stale_replies == 1);
    len = pong(m.sequence, bytes);
    for (size_t i = 0; i < len; ++i) esp_manager_receive(&m, bytes[i]);
    assert(m.state == ESP_READY);
}

static void timeouts(void)
{
    struct esp_manager m;
    esp_manager_init(&m);
    esp_manager_start(&m, UINT32_MAX - 2u);
    esp_manager_step(&m, UINT32_MAX - 1u, true);
    esp_manager_step(&m, UINT32_MAX, true);
    esp_manager_step(&m, 498, true);
    assert(m.state == ESP_REPLY_WAIT);
    esp_manager_step(&m, 499, true);
    assert(m.state == ESP_FAULT && !m.power_enable && m.timeouts == 1);
    esp_manager_start(&m, 1000);
    esp_manager_step(&m, 1500, false);
    assert(m.state == ESP_FAULT && m.timeouts == 2);
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } cases[] = {
        {"parser", parser}, {"invalid", invalid_frames},
        {"supply", supply_and_reply}, {"reset", reset_and_stale},
        {"timeout", timeouts},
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
