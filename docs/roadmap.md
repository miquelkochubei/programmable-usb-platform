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
| [CDC-ACM diagnostic](usb-diag.md), Linux reader, simulated full-speed and high-speed transfers | Enumeration, interrupts, signal quality, actual speed and current |
| [Reproducible bench kit](bench.md), host tests and Cortex-M33 emulation | Equipment, fixture orientation, power limits and first unit assignment |
| Hardware design targets for the LEDs, button, NOR flash and ESP32-C6 | Board drivers, storage services, ESP firmware, application profiles and wireless operation |

## Before the boards arrive

The next four weeks are a proposed sequence. If the boards arrive early,
start with phase 05 sign-off. Keep the two reference images independently
buildable while developing peripheral code. A passing model test leaves its
corresponding physical phase open.

### Week 1 · Firmware boundaries and board I/O

Start with a button debounce test using a simulated clock and GPIO input.
A held button should produce one press, even with contact bounce. Require
a release before accepting the next press. Run these tests before connecting
a real switch.

- [ ] Define the split between [board access](../firmware/stm32/bsp/),
  [application state](../firmware/stm32/app/) and [USB transport](../firmware/stm32/usb/).
  Keep register access in the board layer. Give services explicit time and I/O inputs.
- [ ] Add a separate peripheral test target. Implement GPIO, timer and
  interrupt handling for both LEDs and the button. Test startup levels,
  polarity, debounce, timer wraparound and a missing interrupt.
- [ ] Define bounded event logging and error codes. Preserve the three
  `g_boot` words and their offsets so existing SWD and USB readers still work.
- [ ] Document the scheduling choice. Start from the existing no-OS loop,
  estimate worst-case service delays and decide whether an RTOS is warranted
  before integrating storage and radio traffic.

**Exit evidence.** Native tests replay the input traces deterministically.
The ARM target builds. The existing diagnostics pass unchanged. LED
polarity, button bias and possible interaction between the two await phase 07.

### Week 2 · External NOR flash and configuration

- [ ] Define a flash interface for identity, geometry, read, program, erase
  and ready status. Implement a host model and an STM32 OCTOSPI backend
  for the intended W25Q128 device in quad mode.
- [ ] Model erased contents, one-way bit programming, page boundaries,
  alignment and busy timeouts. Exercise missing and unexpected device IDs.
- [ ] Propose a partition map with a bounded test region. Compare a simple
  versioned configuration record with LittleFS using the same interrupted
  write cases. Document the recovery behavior and storage cost.

**Exit evidence.** Out-of-range writes fail without changing other bytes.
A simulated reset during an update recovers the previous valid configuration
or documented defaults. Phase 09 must confirm the fitted part, geometry
and an approved test region before any physical erase or program test.

### Week 3 · ESP32-C6 bring-up and interprocessor communication

- [ ] Create a minimal ESP-IDF project with version and health reporting.
  Keep the radios idle during link bring-up.
- [ ] Define the STM32-side states for power off, stabilization, reset,
  boot and link readiness. Test that an unavailable ESP cannot block SWD
  diagnostics or CDC status reporting.
- [ ] Specify a small versioned UART protocol with bounded lengths,
  sequence numbers, timeouts and error replies. Use a simulated peer to
  test split frames, bad lengths, duplicate replies and a mid-request reset.
- [ ] Define how the same messages would travel over four-bit SDIO.
  Document buffer ownership and flow control. Keep UART as the initial
  diagnostic and recovery path.

**Exit evidence.** Build the ESP image independently. Replay protocol cases
on the host and demonstrate bounded recovery with a silent peer. Phase 10
must confirm power sequencing, UART operation and then SDIO on the board.

### Week 4 · Integration rehearsal and lab tools

- [ ] Extend the [host tools](../tools/) with a run recorder for board ID,
  firmware hash, timestamps, negotiated speed, reply status and log locations.
  Exercise it against the existing pseudo-terminal tests.
- [ ] Rehearse reset, disconnect, missing flash and ESP restart cases.
  Specify which failures permit degraded operation and when a watchdog
  should intervene. Preserve a failure reason before any automatic restart.
- [ ] Prepare a hardware-in-the-loop runner with a dry-run mode. Keep
  power-up, device selection and destructive storage checks explicit.
  Generate the [run sheet](../tests/hil/run-template.md) and agree on the
  current budget, test equipment and stop conditions.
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
| 07 → 08 | Do the real clocks and board I/O behave as expected? | Verify HSE and PLL separately, check both LEDs and the button, then connect `usb-diag`. Record actual bus speed and every connection attempt. |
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
| Keyboard and mouse HID | A deliberate button press produces one known test event in the lab receiver. Reset and reconnect remain idle. |
| Read-only mass storage | A synthetic fixture mounts read-only. The host reads the expected file hash and writes leave it unchanged. |
| Composite USB | Compare the interfaces and driver bindings reported on each lab OS with the declared profile. Keep the diagnostic channel observable. |
| Wireless management | Begin with authenticated, read-only status. Verify that a radio outage or revoked pairing leaves local control and recovery available. |
| Firmware maintenance | Specify authenticated updates and recovery for both processors, including the proposed UART update path for the ESP. Test interrupted updates before field use. |
| Ethernet over USB | Evaluate link establishment on an isolated test segment. Document driver support and teardown before deciding whether to support the mode. |

The [offensive security research plan](security-research.md) turns these
profiles into controlled tests of device trust, endpoint policy and detection.
