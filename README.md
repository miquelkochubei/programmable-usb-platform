# Programmable USB Platform

A USB-A board for repeatable USB testing, QA automation and authorized
offensive security research. REV0 currently builds two STM32 diagnostics.
The board is awaiting physical bring-up. Keyboard macros, mouse input,
read-only storage, composite devices and Ethernet over USB are planned.

### Top side
![Top side, 3D render](images/usb-platform-top.png)

### Bottom side
![Bottom side, 3D render](images/usb-platform-bottom.png)

## Hardware

- STM32U5A5 with an on-chip USB 2.0 High-Speed PHY.
- ESP32-C6 coprocessor for future Wi-Fi and BLE support. The design provides
  UART, four-bit SDIO, and control of power, reset and boot selection.
- 16 MB Quad-SPI NOR flash for future configuration and test data.

The two-sided REV0 layout measures 46.5 × 21.5 mm. The design targets a
length-matched 90 Ω USB pair on the JLC 7628 stackup, a continuous ground
reference under the high-speed traces and an antenna beyond the board edge.
The images are design renders. Electrical validation is pending.

## Build and test

On Linux use Bash, CMake 3.20+, Ninja, a native C11 compiler, Python 3.9+,
GNU sha256sum and the GNU Arm embedded toolchain with Newlib.
The [USB dependencies](third_party/README.md) are vendored.

```bash
./tools/check.sh host
./tools/check.sh
python3 tools/prepare_bench.py
```

See the [bring-up plan](docs/milestones.md), [reset diagnostic](docs/minimal.md),
[CDC-ACM diagnostic](docs/usb-diag.md) and [bench instructions](docs/bench.md).
Both images build without CubeMX, private board files or a physical device.

## Authors

Co-developed by [Michael Kochubey](https://www.linkedin.com/in/michael-kochubey-089662317/) and [Omer Nachmani](https://www.linkedin.com/in/omer-nachmani/).
