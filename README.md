# Programmable USB Platform

A USB-A board for **offensive security research and USB device testing**.
We’re building it for red teams and endpoint engineers who want to compare
three things in an authorized lab. Which USB interfaces does the host
recognize? Which ones can a user actually access? What does the defender
see in the logs?

**REV0 · Awaiting first boards.** Three STM32 diagnostics pass
software tests. Physical enumeration, negotiated speed and recovery are
still open. The first planned application is a locally triggered keyboard
macro for a QA test window.

[Firmware architecture](docs/firmware-architecture.md) · [Development roadmap](docs/roadmap.md) · [Bring-up checklist](docs/milestones.md) · [Security research](docs/security-research.md)

| Top side | Bottom side |
|:---:|:---:|
| ![REV0 top render with the STM32, radio module and push button](images/usb-platform-top.png) | ![REV0 bottom render with flash, regulators and test pads](images/usb-platform-bottom.png) |

## What works today

| Image | Purpose | Evidence |
|---|---|---|
| [`minimal`](docs/minimal.md) | Check startup memory and the reset clock. Preserve boot stage, error and reset flags in `g_boot` for SWD inspection. | [Reset and fault tests](evidence/03/diagnostics.txt) |
| [`io-diag`](docs/io-diag.md) | Filter button bounce, drive two LEDs and detect a stalled interrupt source. Read recent events in `g_io` over SWD. | [Input traces and ARM checks](evidence/07/io-diag.txt) |
| [`usb-diag`](docs/usb-diag.md) | Report the firmware version and the same three words over USB CDC-ACM. Includes a [Linux reader](tools/usb_status.py). | [USB, reader and Cortex-M33 tests](evidence/04/usb-diag.txt) |

The [latest software run](evidence/07/io-diag.txt) passed 23 host tests and
all three ARM image checks. The two [original diagnostics](evidence/05/bench.txt)
still produce the same BIN files with the same compilers. Cortex-M33
emulation uses synthetic register values. All three diagnostics leave
the external flash and ESP32-C6 unused.

## Try it without a board

On Linux, install Bash, CMake 3.20+, Ninja, a native C11 compiler and Python
3.9+. The following example sends a request through the native TinyUSB
test device and the firmware's CDC parser.

```bash
./tools/check.sh host
printf 'STATUS 87654321\n' | ./build/host/test_usb --respond
```

The simulated device returns this synthetic reset report.

```text
REV0 usb-diag 0.1.0-dev4 87654321 00000003 00000000 0C000000
```

The echoed token identifies this request. The final three fields mean stage
3, no boot error and the injected reset flags.

## Build the firmware

Install GNU Arm GCC and Binutils with the `arm-none-eabi-` prefix, Newlib
and GNU `sha256sum`. The [TinyUSB and CMSIS sources](third_party/README.md)
are included. Builds run offline without CubeMX or the private design files.

```bash
./tools/check.sh                 # Host tests and all three ARM images
./tools/check.sh minimal         # Reset diagnostic only
./tools/check.sh io-diag         # Button, LEDs and timers only
./tools/check.sh usb-diag        # USB diagnostic only
python3 tools/prepare_bench.py   # Two clean builds, comparison and ZIP verification
```

Find the ELF, BIN and MAP files under `build/minimal/`, `build/io-diag/`
and `build/usb-diag/`.
Add `--emulate` to the packaging command with Unicorn installed. The
[bench guide](docs/bench.md) covers the kit, pre-power checks and the first
physical USB query. The default USB IDs are temporary lab values.

## Board design

The two-sided KiCad layout measures 46.5 × 21.5 mm. The design targets a
length-matched 90 Ω USB pair on the JLC 7628 stackup, a continuous ground
reference under the high-speed traces and an antenna beyond the board edge.
The images above are renders. Use the matching production documentation
and an unpowered continuity check to identify fixture contacts.

| Component | Intended role |
|---|---|
| STM32U5A5 | Main controller with an integrated USB 2.0 High-Speed PHY. Pin assignment was prepared in STM32CubeMX. |
| ESP32-C6 | Wi-Fi 6 and Bluetooth LE coprocessor. The STM32 controls power, reset and boot selection. UART bring-up precedes four-bit SDIO. |
| 16 MB Quad-SPI NOR | Storage for configuration, QA fixtures and test data. |

The [application plan](docs/roadmap.md#after-integration) covers keyboard
and mouse profiles, read-only storage, composite USB and a later
Ethernet-over-USB evaluation.

## Authors

Co-developed by [Michael Kochubey](https://www.linkedin.com/in/michael-kochubey-089662317/) and [Omer Nachmani](https://www.linkedin.com/in/omer-nachmani/).
