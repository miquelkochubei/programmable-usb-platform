# ESP32-C6 link preparation

The STM32 controls the coprocessor supply and reset. A [pure C manager](../firmware/common/esp_manager.c)
models power enable, a measured-good supply, a 1 ms reset hold, a version
request, a 500 ms reply deadline and shutdown on an unavailable peer.
Its outputs still need mapping to GPIO and USART1 on the assembled board.
The [ESP-IDF health image](../firmware/esp32c6/README.md) returns status and
version over UART0 without starting the radios.

The UART frame is shared by the [encoder and parser](../firmware/common/link.c)
and the ESP image. It can also be carried as the payload of a future SDIO
transfer. The [Espressif SDIO guide](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c6/api-reference/peripherals/sdio_slave.html)
lists the physical four-bit connections. Host-side SDMMC initialization,
interrupt handling and flow control require separate development.

| Bytes | Meaning |
|---|---|
| `A5 5A` | Frame sync |
| 1 | Protocol version 1 |
| 1 | Message type, 1 PING, 2 PONG, 3 ERROR |
| 2 | Sequence, little endian |
| 1 | Payload length, 0–32 |
| 0–32 | Payload |
| 2 | CRC-16/CCITT-FALSE over version through payload, little endian |

A PING has no payload. A PONG has four bytes containing status 0, protocol
version 1 and the diagnostic major and minor versions. The decoder rejects
bad version, length and CRC. The STM32 manager requires the current
sequence, so a late reply from a prior peer session cannot make the new
session ready. On peer reset it cancels the pending request and issues a
new sequence. On a full MCU reset, the UART receive buffer should be
flushed before starting a new session. This is a health protocol. It does
not grant privileged commands or establish an authenticated channel.

The [host tests](../tests/host/test_link.c) cover split frames, malformed
frames, supply sequencing, silence, a peer reset and stale replies. The
ESP-IDF toolchain is currently absent from this workstation. The
[firmware CI workflow](../.github/workflows/firmware.yml) builds the ESP
project on GitHub after publication. Confirm its result before treating
the ESP image as build-verified. Physical power, UART and SDIO checks remain
in phase 10.
