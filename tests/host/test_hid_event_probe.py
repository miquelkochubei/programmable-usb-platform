"""The F13 receiver must select the intended USB HID interface and reject extras."""

from pathlib import Path
import sys
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from hid_event_probe import EVENT, assess, collect, select_event  # noqa: E402


with TemporaryDirectory() as temp:
    root = Path(temp)
    usb = root / "usb"
    inp = root / "input"
    (usb / "1-2.3").mkdir(parents=True)
    (usb / "1-2.3:1.0").mkdir()
    inp.mkdir()
    (usb / "1-2.3" / "idVendor").write_text("cafe\n")
    (usb / "1-2.3" / "idProduct").write_text("4002\n")
    (usb / "1-2.3:1.0" / "bInterfaceClass").write_text("03\n")
    target = root / "devices/1-2.3/1-2.3:1.0/input/input1/event7"
    target.mkdir(parents=True)
    (inp / "event7").symlink_to(target, target_is_directory=True)
    other = root / "devices/1-4/1-4:1.0/input/input2/event8"
    other.mkdir(parents=True)
    (inp / "event8").symlink_to(other, target_is_directory=True)
    assert select_event(usb, inp, "1-2.3", "cafe:4002") == "event7"
    for invalid in ("cafe:4003", "../1-2.3"):
        try:
            select_event(usb, inp, "1-2.3" if invalid.startswith("cafe") else invalid,
                         invalid if invalid.startswith("cafe") else "cafe:4002")
        except ValueError:
            pass
        else:
            raise AssertionError(f"accepted {invalid}")

    source = root / "events.bin"
    source.write_bytes(b"".join(EVENT.pack(1, 0, typ, code, value) for typ, code, value in
                                ((1, 183, 1), (0, 0, 0), (1, 183, 0))))
    with source.open("rb") as handle:
        events, disconnected = collect(handle.fileno(), 0.1)
    assert [event for event in events if event[0] == 1] == [(1, 183, 1), (1, 183, 0)]
    assert disconnected  # A finite fixture ends; a live capture must stay attached.
    assert assess(events, "triggered")["verdict"] == "as_expected"
    assert assess(events, "triggered", disconnected)["verdict"] == "inconclusive"
    assert assess([], "idle")["verdict"] == "as_expected"
    assert assess(events + [(1, 183, 1)], "triggered")["verdict"] == "unexpected"
    assert assess(events + [(1, 30, 1)], "triggered")["other_key_events"] == 1
    assert assess(events + [(0, 3, 0)], "triggered")["verdict"] == "inconclusive"
print("F13 receiver selects one USB HID path and separates idle, pair, duplicate and disconnect")
