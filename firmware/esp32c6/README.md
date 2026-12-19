# ESP32-C6 UART health image

This isolated ESP-IDF project serves one versioned health request over UART0.
It starts no Wi-Fi, Bluetooth or SDIO driver. Module pin 30 is RXD0/GPIO17,
and pin 31 is TXD0/GPIO16, matching the STM32 USART1 route in the private
board design. The [module pin table](https://www.espressif.com/sites/default/files/documentation/esp32-c6-mini-1-mini-1u_datasheet_en.pdf#page=11)
and [ESP-IDF UART guide](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c6/api-reference/peripherals/uart.html)
are the source for those choices.

With an ESP-IDF environment configured for ESP32-C6, build it independently.
Do not flash REV0 until phase 10 establishes power, reset, boot and UART access.

```bash
cd firmware/esp32c6
idf.py set-target esp32c6
idf.py build
```

The app accepts protocol [PING](../common/link.h) with an empty payload.
It returns a four-byte PONG payload containing status 0, protocol version 1
and diagnostic version 0.1. Other complete requests get an error frame.
The shared parser validates frame length and CRC. A 200 ms input gap discards
an unfinished frame. Host protocol tests run as part of `./tools/check.sh host`.

ESP-IDF is not included in this repository. The host tests compile the shared
protocol code but cannot validate the IDF integration or physical UART.
