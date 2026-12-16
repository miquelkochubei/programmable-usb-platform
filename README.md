# Programmable USB Platform

A programmable USB-A board that plugs straight into the host and can show up as a keyboard, a mouse, a read-only USB drive, or several of these at once. The first firmware version plays keyboard macros, for repetitive data entry, demos and QA testing. A USB network adapter mode (Ethernet over USB) will come later.

Co-developed by Michael Kochubey and Omer Nachmani.

| Top | Bottom |
|---|---|
| ![Top side, 3D render](images/usb-platform-rev0-top.png) | ![Bottom side, 3D render](images/usb-platform-rev0-bottom.png) |

## Hardware

- STM32U5A5 with an on-chip USB 2.0 High-Speed PHY (480 Mbit/s), for faster transfers in USB drive and network modes
- ESP32-C6 (Wi-Fi 6, BLE 5) as a coprocessor. Data goes over 4-bit SDIO, and the MCU updates the ESP32 firmware over UART. The MCU also controls its power, reset and boot pin, so it can turn the radio off
- 16 MB Quad-SPI NOR flash for macros and files

## PCB

- Schematic and PCB in KiCad, Rev 0, 46.5 x 21.5 mm, parts on both sides
- STM32 pin assignment done in STM32CubeMX, with pins chosen to make the routing easier
- 90 ohm USB pair on the JLC 7628 stackup, length-matched
- High-speed lines over continuous GND
- ESP32 antenna past the board edge, no copper under it

## Status

[Rev 0 layout complete / boards ordered]. Firmware in C is in progress.

## Authors

Michael Kochubey designed the schematic and PCB and did the STM32 pin assignment. The firmware is written by Michael Kochubey and Omer Nachmani.
