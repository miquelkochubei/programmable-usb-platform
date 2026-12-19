#include "driver/uart.h"
#include "esp_timer.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "link.h"
#include <stdint.h>

#define HEALTH_UART UART_NUM_0
#define HEALTH_TX 16
#define HEALTH_RX 17
#define HEALTH_BAUD 115200

void app_main(void)
{
    const uart_config_t config = {
        .baud_rate = HEALTH_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    if (uart_driver_install(HEALTH_UART, 1024, 0, 0, NULL, 0) != ESP_OK ||
        uart_param_config(HEALTH_UART, &config) != ESP_OK ||
        uart_set_pin(HEALTH_UART, HEALTH_TX, HEALTH_RX,
                     UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK) {
        return;
    }

    struct link_parser parser = {0};
    int64_t last_byte_us = 0;
    for (;;) {
        uint8_t input[64];
        int count = uart_read_bytes(HEALTH_UART, input, sizeof input,
                                    pdMS_TO_TICKS(10));
        if (count <= 0) continue;
        int64_t now = esp_timer_get_time();
        if (now - last_byte_us > 200000) link_parser_reset(&parser);
        last_byte_us = now;
        for (int i = 0; i < count; ++i) {
            struct link_frame request;
            if (!link_feed(&parser, input[i], &request)) continue;
            struct link_frame reply = {
                .type = LINK_ERROR, .sequence = request.sequence,
                .length = 1, .payload = {1},
            };
            if (request.type == LINK_PING && request.length == 0) {
                reply.type = LINK_PONG;
                reply.length = 4;
                reply.payload[0] = 0;
                reply.payload[1] = LINK_VERSION;
                reply.payload[2] = 0; /* diagnostic major */
                reply.payload[3] = 1; /* diagnostic minor */
            }
            uint8_t output[LINK_MAX_FRAME];
            size_t length = link_encode(output, sizeof output, &reply);
            if (length) uart_write_bytes(HEALTH_UART, output, length);
        }
    }
}
