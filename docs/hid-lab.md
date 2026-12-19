# Local-trigger HID lab controller

The [controller](../firmware/common/hid_lab.c) is board-independent. The
[`hid-lab` image](../firmware/stm32/usb/hid_descriptors.c) declares a boot
keyboard interface and sends reports through TinyUSB. The `composite-lab`
image adds the same HID function to a CDC-ACM diagnostic interface. Both
images start idle and require physical button action to emit a report.

The [USB binding](../firmware/stm32/usb/hid_lab_usb.c) filters SW1 for 20 ms
and supplies USB connection state, endpoint readiness and a wrapping 32-bit
millisecond counter. Calls should be at most 20 ms apart. A longer gap
cancels arming or a pending press. A release report already owed to the host
remains pending across a gap. D1 indicates the armed state. The provisional
board mapping is PB15 for SW1 and PA8 for D1; confirm polarity and UCPD
behavior on the assembled revision before relying on it.

| Operator action | Controller behavior |
|---|---|
| Connect, reset or reconnect | Start disarmed; require an observed button release before arming. |
| Hold the button for 2 s | Arm and request the activity indication. Release the button before a trigger. |
| Short press and release while armed | Queue exactly one F13 key-down report, followed by a neutral key-up report when the transport is ready. Disarm after the release. |
| Hold the trigger for 1 s | Cancel the armed state without a key report. |
| Press again while a report is queued but not sent | Cancel the queued event. |
| HID transport stalls after key-down | Keep the key-up report pending; latch `release_delayed` after 100 ms. Do not start another event. |
| Disconnect | Reset to the disarmed, release-required state. |

The report helper emits the eight-byte boot keyboard format. F13 uses
Keyboard/Keypad usage `0x68` in the [USB HID Usage Tables](https://usb.org/sites/default/files/hut1_2.pdf#page=86).
The key is a distinct lab marker; its handling by an operating system or
application must be verified in the dedicated receiver. No keystroke is
sent merely because the board connects.

Run `./tools/check.sh host` and inspect `hid.*`, `hid.usb` and
`composite.usb`. The first tests cover the application state. The USB tests
exercise the real TinyUSB class through an in-memory controller at both
full and high speed. They verify configuration descriptors, the local arm,
one F13 press and one release; the composite test also exchanges a CDC
status request. `./tools/check.sh hid-lab` and
`./tools/check.sh composite-lab` build separate Arm images. The physical
button, LED, USB path and real host event reception remain unverified on REV0.

The [Linux F13 receiver](../tools/hid_event_probe.py) checks that its event
node belongs to the selected USB port, HID interface and VID/PID before
opening it. It reads only F13 and counts any other key events. The kernel's
[evdev interface](https://docs.kernel.org/input/input.html#event-interface)
reports press as value 1 and release as value 0. In an authorized lab,
replace the port below with the one found in sysfs. Start the triggered
capture before arming and pressing SW1. Save the idle run separately.

```bash
python3 tools/hid_event_probe.py --port 1-2.3 --id cafe:4002 --mode idle --output idle.json
python3 tools/hid_event_probe.py --port 1-2.3 --id cafe:4002 --mode triggered --output triggered.json
```

For the composite image use `--id cafe:4003`. A complete triggered run
expects exactly `[1, 0]` for F13, zero other keys and zero dropped sync
events. A device disconnection or dropped input packet is inconclusive.
For the [matched identity variant](security-research.md#first-attack-mechanism-an-extra-function-inside-a-composite-device),
use `--id cafe:4001` and confirm the selected event belongs to its HID
interface before arming.
The synthetic [receiver test](../tests/host/test_hid_event_probe.py) covers
selection and verdict logic. It cannot establish that a real host delivered
an event.

Use `CAFE:4002` for the HID-only lab image and `CAFE:4003` for the
composite lab image unless project USB IDs are assigned. These defaults are
for isolated lab hosts, not product distribution. The CDC-only diagnostic
uses `CAFE:4001`. `USB_VID` and `USB_PID` can override the example IDs.
