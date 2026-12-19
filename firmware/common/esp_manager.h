#ifndef REV0_ESP_MANAGER_H
#define REV0_ESP_MANAGER_H
#include "link.h"

enum esp_state { ESP_OFF, ESP_POWER_WAIT, ESP_RESET_WAIT,
                 ESP_REPLY_WAIT, ESP_READY, ESP_FAULT };
struct esp_manager {
    struct link_parser parser;
    enum esp_state state;
    uint32_t deadline_ms;
    uint16_t sequence;
    bool power_enable;
    bool reset_release;
    uint8_t request[LINK_MAX_FRAME];
    size_t request_length;
    uint32_t stale_replies;
    uint32_t timeouts;
};

void esp_manager_init(struct esp_manager *manager);
void esp_manager_start(struct esp_manager *manager, uint32_t now_ms);
void esp_manager_stop(struct esp_manager *manager);
void esp_manager_peer_reset(struct esp_manager *manager, uint32_t now_ms);
void esp_manager_step(struct esp_manager *manager, uint32_t now_ms, bool supply_good);
size_t esp_manager_take_request(struct esp_manager *manager, uint8_t *out, size_t capacity);
void esp_manager_receive(struct esp_manager *manager, uint8_t byte);
#endif
