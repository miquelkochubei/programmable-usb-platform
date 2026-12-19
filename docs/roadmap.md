# Firmware development roadmap

**REV0 · 2026-12-19.** The first engineering milestone is a board that
starts reliably, explains failures over SWD, recovers through ROM DFU and
returns its version over USB. The [phase checklist](milestones.md) holds
the acceptance criteria for 00–11. This plan describes what to build next
and which observations must wait for hardware.

## Starting point

| Current baseline | Still open |
|---|---|
| [Reset and fault reporting](minimal.md) in internal flash and SRAM | Real boot configuration, reset causes and SWD access |
| [CDC-ACM diagnostic](usb-diag.md), [HID lab](hid-lab.md), CDC+HID composite and [read-only MSC lab](msc-lab.md) images, with simulated full-speed and high-speed transfers | Enumeration, interrupts, signal quality, actual speed, host input and storage access, and current |
| [Reproducible bench kit](bench.md), host tests and Cortex-M33 emulation | Equipment, fixture orientation, power limits and first unit assignment |
| [I/O diagnostic](io-diag.md), including button filtering and cross-checks between two interrupt sources | Actual pin levels, button bias, clock rates and interrupt delivery |
| [Firmware architecture](firmware-architecture.md), NOR model and ESP UART health protocol | Physical storage and ESP integration, additional application profiles and wireless operation |

## Before the boards arrive

Week 1 is complete in software. The NOR model and ESP UART protocol are
implemented in the host environment. The read-only OCTOSPI probe is also built.
Physical validation and further integration rehearsal are the next
boundaries. The weeks describe a proposed order, not a waiting
period. If boards arrive early, start with phase 05 sign-off. Keep all seven
images independently buildable.
A passing model test leaves the corresponding physical phase open.

The [local-trigger HID controller](hid-lab.md), HID-only image and CDC+HID
composite image are implemented. Their real TinyUSB transfers are tested
against an in-memory device controller. The [Linux policy snapshot tool](../tools/usb_policy_snapshot.py)
records device and interface authorization and driver binding separately.
The [F13 receiver](../tools/hid_event_probe.py) is tested with synthetic
sysfs and input events. The physical USB path and actual host reception
remain open.

The [`msc-lab`](msc-lab.md) image now offers a synthetic FAT12 fixture from
internal Flash only. Native USB transfers and the generated file system pass
software checks. A physical mount, file read, write refusal and policy
decision remain open.

### Week 1 · Firmware boundaries and board I/O

- [x] Define [service boundaries](firmware-architecture.md) between board
  access, application state and USB. Pass time and input samples explicitly.
- [x] Build a separate [GPIO and timer diagnostic](io-diag.md). Test startup
  levels, polarity, button bounce, held-at-reset, wrap and missing interrupts.
- [x] Record eight recent events and latch the first I/O error in `g_io`.
  Keep the three `g_boot` words and their offsets unchanged.
- [x] Choose a cooperative loop for the diagnostics. Estimate sampling delay
  and software work. Set [criteria for reconsidering an RTOS](firmware-architecture.md#scheduling-decision)
  before integrating storage and radio traffic.

**Exit evidence.** [Host and ARM tests](../evidence/07/io-diag.txt) passed
with both reference binaries unchanged. Phase 07 still requires measurements
of D1, D2, SW1 at both D2 levels and actual timing on the assembled board.

### Week 2 · External NOR flash and configuration

- [x] Define a [NOR command interface](storage.md) and host model for the
  intended W25Q128 device. Read and program currently use single-lane
  commands through a pluggable bus adapter.
- [x] Model erased contents, one-way bit programming, page boundaries,
  alignment and busy timeouts. Exercise missing and unexpected device IDs.
- [x] Propose a partition map and compare a two-slot versioned configuration
  record with LittleFS. Replay interrupted and partial writes in the model.
- [x] Build a [read-only OCTOSPI1 probe](nor-diag.md) and exercise its
  register sequence with synthetic inputs in Cortex-M33 emulation.
- [ ] Confirm the actual clock, pin alternate functions, JEDEC ID and quad
  enable on REV0. Integrate physical writes after approving the region.

**Current evidence.** [Native tests](../evidence/09/storage-link.txt) reject
out-of-range writes without changing other bytes and recover a complete
configuration after interrupted updates. The Arm library and read-only probe build. Phase 09 is still open. Phase 09 must confirm the
fitted part, geometry and approved test region before any physical erase.

### Week 3 · ESP32-C6 bring-up and interprocessor communication

- [x] Write a minimal [ESP-IDF health image](../firmware/esp32c6/README.md)
  for UART0. Keep the radios idle. Its independent CI build passed.
- [x] Define [STM32-side states](esp-link.md) for power, a stable rail,
  reset, readiness and timeout. Test a silent peer in the host model.
- [x] Specify a bounded UART frame with version, sequence and CRC. Test
  split frames, bad lengths, old replies and a mid-request reset.
- [ ] Wire the STM32 state machine to verified GPIO and USART1 behavior.
  Confirm that a missing ESP leaves SWD and CDC diagnostics usable.
- [ ] Map the same messages onto four-bit SDIO with explicit transfer
  ownership and flow control. Keep UART as the recovery path.

**Current evidence.** [Protocol tests](../evidence/09/storage-link.txt)
replay fragmented and stale replies and a silent peer. The
[ESP-IDF CI build](https://github.com/miquelkochubei/programmable-usb-platform/actions/runs/50484976748)
passed. Phase 10 must confirm power sequencing,
UART operation and then SDIO on the board.

### Week 4 · Integration rehearsal and lab tools

- [x] Add a [run recorder](../tools/run_record.py) for a selected USB query,
  unit, firmware hash, result and supplied power-off evidence. Rehearse
  synthetic cold, warm and failed trials in a host test.
- [x] Add Linux sysfs lookup for the selected tty's USB parent and negotiated
  speed, plus host-log and power-evidence checksums. Test with a synthetic
  sysfs tree. Confirm the mapping on an actual port during phase 08.
- [x] Rehearse the software portions of reset, USB disconnect, missing flash
  and ESP restart using the [fault matrix](recovery.md). Specify degraded
  behavior and the [watchdog gate](firmware-architecture.md#failure-and-recovery-boundaries).
  Actual combined behavior is pending phase 11.
- [x] Add a [kit preflight](../tools/hil_preflight.py) that verifies every
  packaged file and creates an unapproved [run sheet](../tests/hil/run-template.md).
  It touches no hardware. Physical power-up, device selection and destructive
  storage checks still require equipment, limits and an assembled unit.
- [ ] Confirm the USB identity plan before distributing prototypes. Keep
  the example VID/PID on isolated lab hosts and check the provisional
  descriptor power budget against the eventual board measurements.

**Exit evidence.** A dry run produces a complete report with synthetic
inputs clearly identified. A warm reset never advances the cold-connection
count. Missing devices and timeouts remain visible in the totals.

## When the hardware arrives

| Order | First question | Decision |
|---|---|---|
| 05 → 06 | Does the production revision match the fixture, and are the rails and current within the agreed limits? | Resolve the extra test points shown in the render. Verify unpowered continuity first. Stop on unexpected power behavior. |
| 06 → 07 | Can we identify, reset and recover the MCU? | Record SWD identity, boot options and the independent ROM DFU result. Start with `minimal` and read `g_boot`. |
| 07 → 08 | Do the real clocks and board I/O behave as expected? | Run `io-diag` on MSIS, verify HSE and PLL separately, then connect `usb-diag`. Record actual bus speed and every connection attempt. |
| 09 and 10 | Can each optional device work independently? | Verify NOR identity and readback separately from ESP power, UART and SDIO. Keep STM32 diagnostics available during failures. |
| 11 | Does the combination survive faults? | Repeat power cycles and link interruptions. Retain current traces, host logs, failure reasons and recovery outcomes. |

Use the [bench guide](bench.md) before attaching a probe. The proposed
USB target is **20 consecutive cold connections on one identified setup**.
This is a target for phase 08. There are no REV0 trial results yet.

## After integration

The first proposed application is a locally triggered keyboard macro for
repetitive data entry in a dedicated QA window. Each profile needs a defined
idle state, a visible active indication, a local stop control and an explicit
return to diagnostics after reset.

| Proposed work | First acceptance test |
|---|---|
| Keyboard and mouse HID | The [F13 lab image](hid-lab.md) binds local arm, trigger, cancel and release to TinyUSB HID. Verify one known event in a lab receiver after arrival. Mouse support is still planned. |
| Read-only mass storage | The [synthetic FAT12 image](msc-lab.md) passes native transfers and file-system checks. A physical host must mount it, read the expected file hash and observe write refusal. |
| Composite USB | The CDC+HID image, matched identity variant and [security experiment](security-research.md#first-attack-mechanism-an-extra-function-inside-a-composite-device) are ready in software. Compare interface authorization, driver binding, effective access and policy logs on each lab OS. |
| Wireless management | Begin with authenticated, read-only status. Verify that a radio outage or revoked pairing leaves local control and recovery available. |
| Firmware maintenance | Specify authenticated updates and recovery for both processors, including the proposed UART update path for the ESP. Test interrupted updates before field use. |
| Ethernet over USB | Evaluate link establishment on an isolated test segment. Document driver support and teardown before deciding whether to support the mode. |

The [offensive security research plan](security-research.md) turns these
profiles into controlled tests of device trust, endpoint policy and detection.
