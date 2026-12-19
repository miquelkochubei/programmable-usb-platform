# REV0 bring-up plan

**Updated 2026-12-19.** Phases 01–04 have software evidence. The phase 05
software kit is ready. Confirm the manufacturing revision, equipment and
fixture orientation before starting phase 06. Hardware design files are
maintained separately. The [roadmap](roadmap.md) lists work that can
proceed on a development machine and the [research plan](security-research.md)
defines later endpoint tests.
The seven STM32 images include a [read-only MSC fixture](msc-lab.md);
the [recovery rehearsal](recovery.md) and [kit preflight](../tools/hil_preflight.py)
are software checks only.

The proposed `v0.1.0-bringup` milestone covers phases 00–08. A REV0 unit should
boot repeatedly, expose diagnostics over SWD, recover and report its version
over USB with U2 and U3 unused. Phases 09–11 cover the peripherals and their
combined behavior. Keep results from development boards separate from REV0.

## Before boards arrive

| Phase | Status | Acceptance criteria and evidence |
|---|---|---|
| 00 · Hardware | Firmware pin review complete, production revision pending | The team checked 26 assignments. The [top render](../images/usb-platform-top.png) shows TP8–TP10. Reconcile those labels with the approved build and verify fixture contacts on the unit. |
| 01 · Build | Complete for `minimal` | Two clean builds with the same compiler produced identical binaries. [Tool versions, addresses and hashes](../evidence/01/build.txt). |
| 02 · Reset | Complete in software | The [reset diagnostic](minimal.md) uses internal memory and reads the reset clock. [Three injected RCC cases with two compilers](../evidence/02/startup.txt). |
| 03 · Fault reporting | Complete in software | [Three-word report](minimal.md#read-the-boot-report) with stage, error or exception, and reset flags. [Host and Cortex-M33 results](../evidence/03/diagnostics.txt) cover bounded clock checks, a simulated missing component on the host and direct handler entry in emulation. |
| 04 · USB reporting | Complete in software | [CDC-ACM version and status](usb-diag.md) with FS/HS descriptor tests and host handling of valid, truncated and absent replies. [Results](../evidence/04/usb-diag.txt). Physical USB testing is phase 08. |
| 05 · Bench preparation | Kit verified, equipment and pad orientation pending | [Original kit](../evidence/05/bench.txt), [I/O extension](../evidence/07/io-diag.txt), [equipment checklist](bench.md) and [run record](../tests/hil/run-template.md) prepared. Confirm the actual probe, fixture alignment and approved power limits before connecting a unit. |

## When boards arrive

All physical phases below are pending. U1 is the STM32U5A5, U2 the ESP32-C6
module and U3 the external NOR flash.

| Phase | Acceptance criteria | Evidence to retain |
|---|---|---|
| 06 · Power and recovery | With the approved current limit, verify rails, SWD device ID, ROM DFU entry and return to normal boot. | Unpowered checks, supply traces, SWD and USB logs, boot options. |
| 07 · STM32 | Reach `main`, read `g_boot` after reset and repeat. Run [`io-diag`](io-diag.md) on MSIS. Check both LEDs and SW1 at both D2 levels. Verify HSE and PLL separately. | Register values, `g_io` history, measured clocks, heartbeat period and button observations. |
| 08 · USB | Enumerate `usb-diag`, read the expected version and reconnect. The initial internal target is 20 consecutive cold connections on an identified host. | Per-connection result, negotiated speed and host log. |
| 09 · NOR flash (U3) | Read JEDEC ID first. Restrict write tests to an approved empty region. Compare data after power cycling. | ID, address range and readback comparison. |
| 10 · ESP32-C6 (U2) | Confirm power, reset and boot straps, then UART and four-bit SDIO. U1 diagnostics must survive an unavailable module. | 3V3_ESP and EN traces, UART and SDIO logs. |
| 11 · Integration | Repeat resets, disconnects and missing-device cases after 08–10. Investigate hangs and retest recovery. | Current traces, run totals, failures and recovery outcomes. |

Check ROM DFU independently of application USB. Confirm the boot pattern,
option bytes and HSE requirements against the STM32U59/5A entry in
[ST AN2606](https://www.st.com/resource/en/application_note/an2606-introduction-to-system-memory-boot-mode-stmicroelectronics.pdf).
If DFU fails with valid rails and SWD, continue the independent clock checks
in 07 and keep recovery open.

## Recording results

Use one [run record](../tests/hil/run-template.md) per unit and session.
Keep unredacted bench material private. Update the phase rows when there is
evidence and publish reviewed summaries under [evidence](../evidence/).
