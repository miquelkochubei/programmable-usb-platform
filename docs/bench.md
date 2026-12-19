# REV0 bench kit

**Pre-arrival only · STM32U5A5RJT6 · 2026-12-19.** The software checks can
run with the board unplugged. Equipment, pad orientation, power limits and
boot options still require operator confirmation. No step in the kit programs
a target or changes option bytes.

## Verify the kit

From the project root, run `python3 tools/prepare_bench.py`. Add
`--emulate` with a Python interpreter that has Unicorn installed. The builder
checks the third-party file hashes, copies the software inputs, runs two
clean builds and compares each pair of BIN files. It then extracts the ZIP
under test and verifies the checksums. Find the result under `build/bench/`.
The public build and the kit are independent of private board design files.

After extracting the ZIP, run these commands in its top-level directory.

```bash
sha256sum --strict -c SHA256SUMS
cat BUILD.txt
python3 tools/usb_status.py --help
```

Every checksum should pass. Keep the ZIP checksum with the run. The kit
contains `images/{minimal,io-diag,nor-diag,usb-diag,hid-lab,composite-lab,msc-lab}.{elf,bin,map}`, the exact build inputs,
`checks.log`, a Linux status reader and a blank run sheet.
Use each ELF with its own BIN. Identify `minimal`, `io-diag` and
`nor-diag` by SHA-256. The USB version is also recorded in `firmware/stm32/usb/version.txt`.

From outside the extracted kit, open a new run record with
`python3 <kit>/tools/hil_preflight.py --kit <kit> --output <new-run-dir>`.
This rechecks every packaged checksum, copies the blank run sheet and records
the seven BIN hashes. The result explicitly says hardware and limits are
unapproved. It does not connect to a target or start a power supply.

To repeat the software checks, run `bash tools/check.sh` in the extracted
directory with the compiler versions and USB IDs from `BUILD.txt`. Set
`USB_VID` and `USB_PID` together in the environment for custom IDs. Without
an override, the USB images use example PIDs `4001` through `4004`.
Compare
each `build/<image>/<image>.bin` with the corresponding BIN in `images/`.
ELF debug data and link maps can contain build paths.

## Equipment to confirm before phase 06

| Needed | Confirm and record |
|---|---|
| Current-limited 5 V input through the intended USB path | Approved attach and steady-state limits, current logging, disconnect method and a single VBUS source. Confirm the limit before connecting a PC. |
| DMM and oscilloscope | Continuity and resistance with the board unpowered, rail startup, reset and current transients. Prepare suitable ground leads and a way to observe clock behavior without loading Y1. |
| SWD probe compatible with STM32U5 and the target voltage | Probe model, firmware, adapter pinout, target voltage sensing, SWDIO, SWCLK, NRST and ground. An ST-LINK is one candidate. |
| Fixture or accessible probes | Marked photo of the assembled side, connector edge, probe view, mirrored view if used, and contact alignment against the matching assembly revision. |
| Linux USB host and known data path | USB 2.0 HS-capable port, data-capable extension or measured pass-through, `lsusb`, kernel log access, CDC-ACM driver and Python 3.9+. Identify the port and any hub. |

With an ST-LINK configuration, this optional offline check should print
`stm32u5x.cpu` and exit before opening a probe. Confirm the adapter and
security configuration separately on the actual board.

```bash
openocd -f interface/stlink.cfg -f target/stm32u5x.cfg -c 'echo [target names]; shutdown'
```

## Arrival checklist

1. Copy `tests/hil/run-template.md` to a private run directory outside the kit.
   Record the PCB revision, unit, manufacturing package ID, firmware checksums,
   instrument models, limits and stop conditions.
2. With the board unpowered, inspect assembly, connector orientation, shorts
   and rail resistance. Match the fixture to a marked PCB view and verify
   continuity against the board documentation for the actual production run.
   The published render shows additional test points. Resolve the revision
   and pad labels before using a fixture.
3. Confirm ground, voltage reference, SWDIO, SWCLK and NRST on the unpowered
   assembly. Leave debugger power output disconnected. Preserve boot strap
   defaults. Record orientation and measured continuity in the private run sheet.
4. Stop if orientation, polarity, source isolation or the approved limit
   remains uncertain. In phase 06 disconnect on a current limit trip, a rail
   outside the agreed tolerance, unexpected heating or ESP back-power.
   Capture the STM32 rail relative to ground, the ESP regulator enable and
   the ESP supply rail.
5. Check SWD identity and actual boot options before using any image.
   All seven assume internal flash at `0x08000000` with TrustZone disabled.
   Confirm ROM DFU entry and return to normal boot independently using the
   STM32U59/5A section of [ST AN2606](https://www.st.com/resource/en/application_note/an2606-introduction-to-system-memory-boot-mode-stmicroelectronics.pdf).
6. In phase 07 use `minimal` first. Expect `g_boot.stage == 3` and
   `g_boot.error == 0` at `Idle_Loop`. Record `p/x g_boot` and
   `x/wx 0x46020cf4` in GDB.
7. Still in phase 07, run `io-diag` on MSIS. This image drives both LEDs.
   Expect D2 to toggle every 500 ms nominally. Check that PB15 stays high
   with SW1 released at both D2 levels. Hold and release SW1. Expect D1 to
   follow the filtered press and `g_io.presses` to increment once. Reset with
   SW1 down and check that it takes a stable release and a new press to count.
   Save `p/x g_boot` and `p g_io` with the matching ELF. Expect stage 3,
   zero errors and advancing `ms` and `updates`. Use the run sheet for details.
8. Verify HSE and PLL operation separately. In phase 08 use `usb-diag` after
   those checks. In phase 09, use [the read-only NOR probe](nor-diag.md)
   after confirming the fitted part and the OCTOSPI pins.

## Rehearse a run record

The kit contains a synthetic run fixture and a recorder. The following
command writes a local summary. The fixture deliberately contains one
successful cold trial, one warm query and two failures. The report labels
all entries synthetic and records zero physical cold successes.

```bash
python3 tools/run_record.py --dry-run tests/fixtures/run-synthetic.json \
  --output build/rehearsal.json
```

For a physical USB query, select a tty, unit, exact BIN, expected version,
start kind and output path explicitly. A cold trial also needs an operator
log file documenting power removal. Pass `--host-log` with a saved kernel or
policy log if available. The tool resolves the tty's USB parent in Linux
sysfs and records its bus/device numbers, VID/PID and negotiated speed. It
also records SHA-256 hashes of the supplied logs. A cold query without a
resolved USB parent does not count toward the physical target. The tool
cannot verify power removal electrically or interpret a host policy log.

## Phase 08 USB observation

The provisional `CAFE:4001` pair is shared example space. Keep it on an
isolated lab host and verify the physical port and product string before
opening a tty. Record `lsusb -t`, `lsusb -v` for the selected bus/device,
and the kernel attach log. Confirm the CDC-ACM port's USB parent. Replace
the example tty with that device.

```bash
python3 tools/usb_status.py /dev/ttyACM0 --expect "$(cat firmware/stm32/usb/version.txt)"
```

Save the JSON and exit status. Expect `ok`, the selected version, stage 3 and
zero error. A missing tty is an I/O failure. An open tty that returns no
bytes is `absent`. A short line without LF is `truncated`. On failure, record
`g_boot` with the matching ELF before reset. Stages 5–11 cover power, HSE,
flash latency, PLL, system clock, PHY and stack startup in that order.
The USB descriptor declares 100 mA provisionally. Use measurements and
the approved power budget to review it.

Record each cold connection individually, including failures. Verify power
removal between trials. The proposed phase 08 target is 20 consecutive cold
connections on one documented setup. A repeated read on a powered board
counts as a warm query.

## Security profile rehearsal

After the diagnostic and the current budget have passed on the physical
board, run `hid-lab` and `composite-lab` on an isolated test host. The images
declare a provisional 100 mA budget. Confirm SW1, D1 and the USB identity
before an operator arms either image. Use
`python3 tools/usb_policy_snapshot.py <port> --output <trial>.json` to save
device and interface authorization and driver binding. The snapshot cannot
prove that an input event reached the host or that a policy alert fired;
record those as separate observations. Follow the
[security experiment](security-research.md#first-attack-mechanism-an-extra-function-inside-a-composite-device).
Use the [F13 receiver](hid-lab.md) for separate idle and triggered captures.
For the composite image's CDC channel, use `tools/usb_status.py` with
`--profile comp-lab` and the expected version. A profile mismatch means
the selected tty did not return the requested firmware profile.

After `usb-diag` passes, the [MSC fixture](msc-lab.md) can be tested on the
same isolated host. Record its mount decision, the file hash, refused write
and policy event separately. It does not use U3 and is not a writable
transfer channel.
