#include "esp_manager.h"

void esp_manager_init(struct esp_manager *m)
{
    *m = (struct esp_manager){0};
}

void esp_manager_stop(struct esp_manager *m)
{
    m->state = ESP_OFF;
    m->power_enable = false;
    m->reset_release = false;
    m->request_length = 0;
    link_parser_reset(&m->parser);
}

void esp_manager_start(struct esp_manager *m, uint32_t now_ms)
{
    esp_manager_stop(m);
    m->power_enable = true;
    m->state = ESP_POWER_WAIT;
    m->deadline_ms = now_ms + 500u;
}

void esp_manager_peer_reset(struct esp_manager *m, uint32_t now_ms)
{
    if (!m->power_enable) return;
    m->reset_release = false;
    m->state = ESP_RESET_WAIT;
    m->deadline_ms = now_ms + 1u;
    m->request_length = 0;
    link_parser_reset(&m->parser);
}

static bool reached(uint32_t now, uint32_t deadline)
{
    return (int32_t)(now - deadline) >= 0;
}

void esp_manager_step(struct esp_manager *m, uint32_t now_ms, bool supply_good)
{
    switch (m->state) {
    case ESP_POWER_WAIT:
        if (!supply_good) {
            if (reached(now_ms, m->deadline_ms)) {
                esp_manager_stop(m);
                m->state = ESP_FAULT;
                ++m->timeouts;
            }
            return;
        }
        /* A 1 ms hold after the observed stable rail exceeds the 50 us
           minimum EN sequencing allowance. */
        m->state = ESP_RESET_WAIT;
        m->deadline_ms = now_ms + 1u;
        return;
    case ESP_RESET_WAIT:
        if (!supply_good) {
            esp_manager_stop(m);
            m->state = ESP_FAULT;
            return;
        }
        if (!reached(now_ms, m->deadline_ms)) return;
        m->reset_release = true;
        ++m->sequence;
        struct link_frame ping = {.type = LINK_PING, .sequence = m->sequence};
        m->request_length = link_encode(m->request, sizeof m->request, &ping);
        m->state = ESP_REPLY_WAIT;
        m->deadline_ms = now_ms + 500u;
        return;
    case ESP_REPLY_WAIT:
        if (!supply_good || reached(now_ms, m->deadline_ms)) {
            esp_manager_stop(m);
            m->state = ESP_FAULT;
            ++m->timeouts;
        }
        return;
    case ESP_READY:
        if (!supply_good) {
            esp_manager_stop(m);
            m->state = ESP_FAULT;
        }
        return;
    case ESP_OFF:
    case ESP_FAULT:
        return;
    }
}

void esp_manager_receive(struct esp_manager *m, uint8_t byte)
{
    struct link_frame frame;
    if (m->state != ESP_REPLY_WAIT || !link_feed(&m->parser, byte, &frame)) return;
    if (frame.sequence != m->sequence) {
        ++m->stale_replies;
        return;
    }
    if (frame.type != LINK_PONG || frame.length != 4 ||
        frame.payload[0] != 0 || frame.payload[1] != LINK_VERSION) {
        ++m->parser.rejected;
        return;
    }
    m->state = ESP_READY;
    m->request_length = 0;
}

size_t esp_manager_take_request(struct esp_manager *m, uint8_t *out, size_t capacity)
{
    if (!out || capacity < m->request_length) return 0;
    size_t length = m->request_length;
    for (size_t i = 0; i < length; ++i) out[i] = m->request[i];
    m->request_length = 0;
    return length;
}
