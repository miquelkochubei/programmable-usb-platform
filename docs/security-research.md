# Offensive security research plan

**Implemented pre-board experiment, pending physical validation.** The
research question is what access a person with brief physical access to a
USB port receives under a defined endpoint policy, and whether the defender
can account for each decision. Four independently built USB profiles now
support a controlled comparison. No endpoint assessment result is claimed.

## Scope and baseline

Use an authorized test host, a named operator, an agreed policy and synthetic
fixtures. Record the host image, policy revision, board and firmware versions,
USB port and time source before a run. Keep a local stop control and start
every profile idle. Limit observations to the test device and lab receiver.

Start with the physical [phase 08](milestones.md#when-boards-arrive) CDC
baseline. Record the expected decision **before** each trial. Separate four
observations that are easy to conflate.

1. **Attachment.** Did the host see a device on the selected port?
2. **Enumeration.** Which configuration and interfaces did the host report?
3. **Access.** Which drivers bound and which interfaces reached the lab receiver?
4. **Visibility.** Which policy decision, audit event or alert can a defender
   correlate to the same connection?

A missing CDC reply alone cannot establish that a security control blocked
the device. First confirm that the known-good control succeeds and record
whether the device enumerated, a driver bound and the reader opened the port.

## First attack mechanism: an extra function inside a composite device

**Hypothesis.** A policy configured for one USB function or one device
identity might permit an additional HID interface when both are presented
as one composite device. This is a test question, not a claim of a bypass.
The attacker-controlled surface is the device's descriptors and interfaces;
the security decision belongs to the host. Linux supports both whole-device
and [per-interface authorization](https://docs.kernel.org/usb/authorization.html),
so record both before interpreting a trial.

| Firmware image | Example lab ID | Declared interfaces | Triggered action |
|---|---|---|---|
| `usb-diag` | `CAFE:4001` | CDC control + data | Version and status request only |
| `hid-lab` | `CAFE:4002` | HID boot keyboard | One F13 press/release after local arm and trigger |
| `composite-lab` | `CAFE:4003` | CDC control + data + HID boot keyboard | Independent CDC status and local HID marker |
| `composite-lab` with matched identity | `CAFE:4001` | The same three composite interfaces | The same device descriptor and identity strings as `usb-diag`; the configuration adds HID |
| [`msc-lab`](msc-lab.md) | `CAFE:4004` | One read-only MSC interface | Synthetic FAT12 file for mount, read and write-refusal observations |

The distinct-ID runs inventory the profiles. For the policy hypothesis,
compare `usb-diag` with the matched composite image on the same isolated
host and port. Build the latter separately so it cannot overwrite the
ordinary composite image:

```bash
BUILD_ROOT=/tmp/usb-matched MATCH_CDC_IDENTITY=1 ./tools/check.sh composite-lab
```

The matched image uses the CDC image's VID/PID and product string; its CDC
status reply still identifies itself as `comp-lab`. Record the exact BIN
hash, device descriptor, interface list and policy revision for each run.
This isolates the addition of a HID interface better than comparing two
different PIDs. A policy may use more than these identity fields, so a
matching descriptor alone does not predict its decision.

Use the same isolated host and policy revision for each trial. Before
attaching a profile, write the expected decision for the device and each
interface. After attachment, save enumeration and interface binding with
`python3 tools/usb_policy_snapshot.py <port> --output <trial>.json`.
The tool reads the selected device in `/sys/bus/usb/devices`; it does not
change authorization. An interface's `authorized` value, driver symlink and
`access_observed` field are deliberately separate. A missing driver is not
proof that the policy denied it. Record an input event with the
[port-scoped F13 receiver](../tools/hid_event_probe.py) after the operator's
local trigger, and correlate policy or alert
logs with the same attachment. Stop and classify the trial as inconclusive
if the firmware fails to enumerate, the selected port is uncertain or
telemetry is missing.

The pre-board [host tests](../tests/host/test_hid_usb.c) exercise real TinyUSB
enumeration and CDC/HID transfers through an in-memory controller at full
and high speed, including the matched identity. The [policy snapshot test](../tests/host/test_policy_snapshot.py)
checks a synthetic Linux sysfs tree with CDC allowed and HID denied. These
tests establish the device's intended behavior and the collector's data
model; they do not test a real endpoint control or the physical USB path.
The receiver has synthetic selection and verdict tests but no physical
observation yet.

The CDC status parser is another trust boundary: a connected host can send
arbitrary bytes and split a request at any USB transfer boundary. The
[`usb.malformed` campaign](../tests/host/test_usb.c) sends 400 reproducible
malformed streams at both speeds and requires a valid status exchange after
each one. This tests recovery from hostile input in the native TinyUSB
model; it is not evidence about physical endpoint policy.

## Experiments and development tasks

| Study | Build or prepare | Comparison and deliverable |
|---|---|---|
| USB admission policy | The implemented profile inventory and [read-only Linux snapshot](../tools/usb_policy_snapshot.py); policy log adapter still planned | Compare explicitly allowed and denied lab profiles on the same host. Produce an expected-versus-observed table, with inconclusive runs marked separately. |
| Composite-device trust | The implemented CDC+HID image and a dedicated receiver for each interface | Compare individually approved functions with the same functions grouped together. Report driver binding, effective access and policy evidence per interface. |
| HID visibility | The [local-trigger F13 image](hid-lab.md), a physical button and activity indication, plus a dedicated test window with an event counter | Compare an idle connection with one operator-triggered test event. Verify that the receiver sees exactly the intended event and that disconnect leaves no input active. |
| Removable-media policy | The implemented [read-only FAT12 fixture](msc-lab.md) with a known file hash | Compare mount decisions, read access, write refusal and endpoint events against the configured policy. Check fixture integrity after the run. |
| Detection and recovery | A timeline joining device status, host enumeration, policy logs and alert timestamps | Compare cold attach, warm reset and reconnect. Measure missing events, duplicate alerts and observation delay. Record recovery after an interrupted session. |
| Platform self-protection | A review of the USB, radio, configuration and firmware-update trust boundaries | Test unpaired status requests, invalid configurations and interrupted updates with fixtures. Verify local stop, recovery and preservation of the last valid state. |

The MSC fixture adds a separate host trust boundary. A host can send
arbitrary SCSI commands and offsets. The application accepts only bounded
reads, exposes no NOR contents and rejects writes. The native test exercises
`READ(10)`, `MODE SENSE(6)` and rejected `WRITE(10)` through TinyUSB at both
speeds; it does not establish how any real endpoint policy treats removable
media. The USB and ESP update paths remain unimplemented. Their design must
define authenticated images, rollback and a recovery route before they are
made remotely reachable. The current UART health protocol is not an update
authorization mechanism.

For the first host adapters, use the Linux kernel's
[USB device and interface authorization](https://docs.kernel.org/usb/authorization.html)
model and Microsoft's [device installation policy guide](https://learn.microsoft.com/en-us/windows/client-management/client-tools/manage-device-installation-with-group-policy).
Keep installation, driver binding and actual access as separate fields.
Use [usbmon](https://docs.kernel.org/usb/usbmon.html) on a dedicated Linux
test bus when timing evidence is needed.

## Reporting and retest

Use one row per profile, interface and trial. Keep identifiers and raw captures
in the private lab record. Publish sanitized results with the relevant
software versions and enough context to reproduce the comparison.

| Trial | Host and policy | Profile / interface | Expected decision | Enumerated | Driver bound | Observed access | Audit event / delay | Verdict |
|---|---|---|---|---|---|---|---|---|
| Pending | | | | | | | | |

Classify each result as **as expected**, **unexpected access**, **unexpected
denial** or **inconclusive**. Record missing telemetry separately. For a
confirmed discrepancy, document impact, propose a policy or implementation
change and repeat the same trial and control after remediation.
