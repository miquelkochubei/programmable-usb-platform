# Pre-board failure and recovery rehearsal

The current images are separate executables. The table below connects each
software fault injection to the expected degradation and the measurement
that still needs an assembled REV0. It does not claim a combined firmware
or physical recovery result.

| Fault | Executed software check | Expected degraded behavior | Physical decision left open |
|---|---|---|---|
| Reset or startup clock failure | `boot.normal`, `boot.clock_unready`, `boot.clock_unstable` and ARM reset injection | Keep the boot stage and first error in `g_boot`; park for SWD when startup fails. | Compare actual reset flags, clock behavior and ROM DFU return. |
| USB disconnect during HID activity | `hid.disconnect`, `hid.delayed_release` and native HID USB transfer test | Cancel activity on disconnect and start reconnect idle. While still connected, retain a pending key-up until the transport accepts it. | Observe host key release and reconnect after physical cable removal. |
| Missing or unexpected NOR | `storage.identity`, `storage.timeout`, `storage.power_cuts`; read-only `nor-diag` image | Never issue a write-enable or erase for an unknown ID. Keep the last complete configuration or defaults. | Check the fitted part and approved scratch region before physical writes. |
| ESP restart, stale reply or silence | `esp.reset`, `esp.timeout`, `esp.supply` | Expire the old sequence; reject its delayed reply. Fault or disable the optional ESP service while STM32 diagnostics remain independent. | Measure rail, EN, UART and STM32 responsiveness with U2 unavailable. |
| MSC host write or invalid read | `msc.usb` at full and high speed | Report write protection; fail `WRITE(10)`; reject out-of-range reads without modifying the synthetic volume. | Record mount, file hash, write result and policy event on an isolated host. |

Run `./tools/check.sh host` and the image-specific emulations before using
the [bench kit](bench.md). The existing [run recorder](../tools/run_record.py)
counts a warm query separately from a cold attachment and keeps missing or
truncated responses in the totals. Its synthetic fixture is a rehearsal,
not evidence of a board connection.

The diagnostics currently park on faults and leave a reason available over
SWD. An automatic watchdog is deliberately not enabled. `g_boot` is cleared
by reset, so enabling one now could erase the fault evidence. The
[watchdog gate](firmware-architecture.md#failure-and-recovery-boundaries)
requires a validated retained record, an observed service deadline and
a bounded restart policy. Optional NOR and ESP absence alone must never
trigger a core reboot loop.
