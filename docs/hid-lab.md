# Local-trigger HID lab controller

The [controller](../firmware/common/hid_lab.c) is a board-independent part
of the first proposed USB profile. It is not a USB HID image yet: it does
not declare a HID interface or send a report through TinyUSB. This split
lets us test activation and stop behavior before choosing a board mapping.

The caller supplies a debounced button state, USB connection state,
endpoint readiness and a wrapping 32-bit millisecond counter. Calls should
be at most 20 ms apart. A longer gap cancels arming or a pending press. A
release report already owed to the host remains pending across a gap.
The caller should drive an activity LED from `hid_lab_armed`.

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

Run `./tools/check.sh host` and inspect `hid.*`. The tests cover arm and
trigger sequences, cancellation, endpoint backpressure, a delayed release,
disconnect, a held button at connection and counter wrap. A future HID
image must bind the output to a real USB endpoint and the normalized board
button, then prove report order and key release on the chosen lab hosts.
The physical button, LED and USB path remain unverified on REV0.
