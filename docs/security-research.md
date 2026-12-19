# Offensive security research plan

**Proposed lab work.** The research question is what access a person with
brief physical access to a USB port receives under a defined endpoint
policy, and whether the defender can account for each decision. The current
firmware provides CDC diagnostics. The additional USB profiles and studies
below are planned. No endpoint assessment results are claimed.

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

## Experiments and development tasks

| Study | Build or prepare | Comparison and deliverable |
|---|---|---|
| USB admission policy | A profile inventory and a collector for device and interface decisions | Compare explicitly allowed and denied lab profiles on the same host. Produce an expected-versus-observed table, with inconclusive runs marked separately. |
| Composite-device trust | A fixed, documented composite descriptor and a harmless receiver for each interface | Compare individually approved functions with the same functions grouped together. Report driver binding, effective access and policy evidence per interface. |
| HID visibility | The [local-trigger F13 controller](hid-lab.md), a physical button and activity indication, plus a dedicated test window with an event counter | Compare an idle connection with one operator-triggered test event. Verify that the receiver sees exactly the intended event and that disconnect leaves no input active. |
| Removable-media policy | A read-only volume with synthetic files and a known manifest | Compare mount decisions, read access, write refusal and endpoint events against the configured policy. Check fixture integrity after the run. |
| Detection and recovery | A timeline joining device status, host enumeration, policy logs and alert timestamps | Compare cold attach, warm reset and reconnect. Measure missing events, duplicate alerts and observation delay. Record recovery after an interrupted session. |
| Platform self-protection | A review of the USB, radio, configuration and firmware-update trust boundaries | Test unpaired status requests, invalid configurations and interrupted updates with fixtures. Verify local stop, recovery and preservation of the last valid state. |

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
