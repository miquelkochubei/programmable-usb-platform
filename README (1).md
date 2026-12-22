# Programmable USB Platform

A USB-A board for **offensive security research and USB device testing**.

We’re building it for red teams and endpoint engineers who want to compare
three things in an authorized lab. Which USB interfaces does the host
recognize? Which ones can a user actually access? What does the defender
see in the logs?

**REV0 · Awaiting first boards.** Four STM32 diagnostics and three security lab images pass
software tests. Physical enumeration, negotiated speed and recovery are
still open. The first security experiment compares CDC, locally triggered
HID and their composite profile under a defined host policy.

[Firmware architecture](docs/firmware-architecture.md) · [Storage](docs/storage.md) · [ESP link](docs/esp-link.md) · [Development roadmap](docs/roadmap.md) · [Bring-up checklist](docs/milestones.md) · [Security research](docs/security-research.md)

## Board overview

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="usb-a-poc/USB-A-POC.png">
  <source type="image/webp" srcset="usb-a-poc/USB-A-POC.webp">
  <img src="usb-a-poc/USB-A-POC.png" width="1200" alt="White USB-A board rotating to show the front and back">
</picture>

| Top side | Bottom side |
|:---:|:---:|
| ![REV0 top render with the STM32, radio module and push button](images/usb-platform-top.png) | ![REV0 bottom render with flash, regulators and test pads](images/usb-platform-bottom.png) |

## What works today

| Image | Purpose | Evidence |
|---|---|---|
| [`minimal`](docs/minimal.md) | Check startup memory and the reset clock. Preserve boot stage, error and reset flags in `g_boot` for SWD inspection. | [Reset and fault tests](evidence/03/diagnostics.txt) |
| [`io-diag`](docs/io-diag.md) | Filter button bounce, drive two LEDs and detect a stalled interrupt source. Read recent events in `g_io` over SWD. | [Input traces and ARM checks](evidence/07/io-diag.txt) |
| [`nor-diag`](docs/nor-diag.md) | Read JEDEC ID and the first 16 flash bytes through OCTOSPI1. Report status over SWD. | [ARM register emulation](evidence/09/storage-link.txt) |
| [`usb-diag`](docs/usb-diag.md) | Report the firmware version and the same three words over USB CDC-ACM. Includes a [Linux reader](tools/usb_status.py). | [USB, reader and Cortex-M33 tests](evidence/04/usb-diag.txt) |
| [`hid-lab`](docs/hid-lab.md) | Require a local button arm and trigger before one F13 HID press/release. | [Software and emulation checks](evidence/preboard/usb-security.txt) |
| [`composite-lab`](docs/security-research.md#first-attack-mechanism-an-extra-function-inside-a-composite-device) | Expose CDC diagnostics and the locally triggered HID function together to study interface-level policy. | [Software and emulation checks](evidence/preboard/usb-security.txt) |
| [`msc-lab`](docs/msc-lab.md) | Expose a synthetic read-only FAT12 volume to study removable-media policy. It never accesses external NOR. | [Software, FAT and recovery checks](evidence/preboard/msc-recovery.txt) |

The [latest software run](evidence/preboard/msc-recovery.txt) passed 50 host tests
and all seven ARM image checks. The [storage and ESP run](evidence/09/storage-link.txt)
records fault-model results. The [I/O run](evidence/07/io-diag.txt) records
button and LED emulation.

The two [original diagnostics](evidence/05/bench.txt)
still produce the same BIN files with the same compilers. Cortex-M33
emulation uses synthetic register values. The storage and ESP link modules
compile for Arm and have host models. The `nor-diag` image is prepared to
read external flash on a board. Its bus behavior is not yet measured.

All STM32 images keep the ESP32-C6 idle.
The separate [ESP32-C6 health image](firmware/esp32c6/README.md) passes its
[ESP-IDF CI build](https://github.com/miquelkochubei/programmable-usb-platform/actions/runs/50484976748).

The [HID lab images](docs/hid-lab.md) send reports through the TinyUSB HID
class in a simulated host test. A [Linux F13 receiver](tools/hid_event_probe.py)
is prepared. A [matched-identity composite variant](docs/security-research.md#first-attack-mechanism-an-extra-function-inside-a-composite-device)
isolates the added HID interface in a policy comparison. Actual host
reception remains untested.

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
are included. Builds run offline without CubeMX or private design files.

```bash
./tools/check.sh                 # Host tests and all seven ARM images
./tools/check.sh minimal         # Reset diagnostic only
./tools/check.sh io-diag         # Button, LEDs and timers only
./tools/check.sh nor-diag        # Read-only NOR probe
./tools/check.sh usb-diag        # USB diagnostic only
./tools/check.sh hid-lab         # Locally triggered HID lab image
./tools/check.sh composite-lab   # CDC + HID policy lab image
./tools/check.sh msc-lab         # Synthetic read-only mass storage
python3 tools/prepare_bench.py   # Two clean builds, comparison and ZIP verification
```

Find the ELF, BIN and MAP files under `build/minimal/`, `build/io-diag/`,
`build/nor-diag/`, `build/usb-diag/`, `build/hid-lab/`,
`build/composite-lab/` and `build/msc-lab/`.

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
