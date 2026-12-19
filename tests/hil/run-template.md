# Board test record

Copy this file to a private run directory, for example
`bench-runs/06/rev0-01/YYYY-MM-DD-run-01/` in the checkout. Keep board
drawings, unit identifiers, photos, host identifiers and raw traces private.
Publish only reviewed summaries.
Record expectations and stop conditions before power-up. Mark unused rows
as skipped. Distinguish a cold start from a reset and a development board
from REV0.

| Run information | Value |
|---|---|
| Date, time, operator and phase | |
| Objective and starting state | |
| Board model, PCB revision and unit ID | |
| Schematic hash, manufacturing package ID and fixture photo | |
| Bench ZIP name, SHA-256 and extracted checksum result | |
| Supply, approved current limit, instruments and stop conditions | |
| Host, OS, probe model and firmware, adapter, USB port and data path | |
| Firmware version, binary hash or ROM and boot options | |

## Fixture identification

Check the actual assembly and manufacturing revision. Record the private
drawing reference, view direction, net-to-contact assignments and continuity
measurements in the lab record. A render alone cannot establish the wiring.

## Phase 05 sign-off before connection

- [ ] Equipment present, including DMM, scope, controlled VBUS source and SWD probe
- [ ] PCB side, connector edge, fixture view and mirror direction marked on the photo
- [ ] Fixture continuity recorded on the unpowered unit, including ground and reference
- [ ] Probe power output disconnected, single VBUS source and current limit confirmed
- [ ] Expected rail tolerances, disconnect criteria and operator recorded

Record discrepancies and the decision to proceed or stop here. Leave unverified
boxes open.

## Measurements

| Check | Expected and tolerance | Observed with units | Pass / fail / skipped | Evidence |
|---|---|---|---|---|
| Unpowered inspection and rail resistance | | | | |
| Attach and steady-state current | | | | |
| STM32 supply relative to ground | | | | |
| ESP regulator disabled, enable level and rail voltage | Check for back-power | | | |
| SWD identification and NRST | | | | |
| ROM DFU enumeration and normal boot recovery | | | | |
| Reset diagnostic at Idle_Loop | stage 3, error 0 | | | |
| Reset source and debugger reset mode | Record reset_flags and RCC_CSR[31:25] together | | | |
| Unexpected stop at Fault_Loop | Save stage, error, reset_flags and IPSR before resetting | | | |
| HSE and PLL1R | 16 MHz and 160 MHz targets, specify method and tolerance | | | |
| `io-diag` startup and progress | Stage 3, both errors zero, `ms` and `updates` advancing | | | |
| D1 and D2 initial levels, D2 period | Both low at setup, 500 ms nominal D2 half-period, record tolerance | | | |
| PB15 at both PB14 levels, UCPD_DBDIS | High released, low pressed, guard bit set | | | |
| SW1 press, hold, bounce and release | D1 follows filtered state, one press and release pair in `g_io.history`, 20 ms nominal filter | | | |
| SW1 held through reset | D1 low and count zero until stable release and fresh press | | | |
| ESP regulator enabled, rail and module enable | Rail stable for at least 50 µs before EN rises | | | |

## Phase 08 USB log

Copy the row for each trial. Record failed attaches even when no tty appears.
Save the device and configuration descriptors, kernel attach log, negotiated
speed and reader JSON with each result. Check the version against the kit's
`BUILD.txt`. The proposed target is 20 consecutive cold connections.

| Trial and time | Cold / warm and power-off evidence | Port, VID/PID, speed and tty | Version, stage, error and flags | Exit code and result | Log path |
|---|---|---|---|---|---|
| 01 | | | | | |

## Operator assessment

- Verified observations and supporting files
- Deviations, skipped checks and remaining risks
- Next measurement or corrective action
- Phase decision and operator
