#!/usr/bin/env python3
"""Count only F13 events from a selected USB HID interface on Linux."""

import argparse
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import re
import select
import struct
import time

from usb_policy_snapshot import DEVICE_NAME, read


EVENT_NAME = re.compile(r"event[0-9]+\Z")
USB_ID = re.compile(r"[0-9a-fA-F]{4}:[0-9a-fA-F]{4}\Z")
EVENT = struct.Struct("@llHHi")  # Native Linux input_event on this host ABI.
EV_KEY = 1
KEY_F13 = 183


def select_event(usb_root, input_root, port, usb_id, requested=None):
    if not DEVICE_NAME.fullmatch(port) or not USB_ID.fullmatch(usb_id):
        raise ValueError("select a USB port and four-digit VID:PID")
    actual = f"{read(usb_root / port / 'idVendor')}:{read(usb_root / port / 'idProduct')}"
    if actual.lower() != usb_id.lower():
        raise ValueError(f"{port} has {actual}, expected {usb_id}")
    if requested and not EVENT_NAME.fullmatch(requested):
        raise ValueError("event selection must look like event12")
    candidates = []
    for path in sorted(input_root.glob("event*")):
        if not EVENT_NAME.fullmatch(path.name) or (requested and path.name != requested):
            continue
        parts = path.resolve().parts
        interfaces = [part for part in parts if part.startswith(port + ":")]
        if port not in parts or len(interfaces) != 1:
            continue
        if read(usb_root / interfaces[0] / "bInterfaceClass") != "03":
            continue
        candidates.append(path.name)
    if len(candidates) != 1:
        raise ValueError(f"expected one matching HID event node; found {candidates}")
    return candidates[0]


def assess(events, mode, disconnected=False):
    f13 = [value for typ, code, value in events if typ == EV_KEY and code == KEY_F13]
    other = sum(1 for typ, code, _ in events if typ == EV_KEY and code != KEY_F13)
    dropped = sum(1 for typ, code, _ in events if typ == 0 and code == 3)
    expected = [] if mode == "idle" else [1, 0]
    unexpected = other > 0 or len(f13) > len(expected) or any(
        value != target for value, target in zip(f13, expected))
    verdict = "unexpected" if unexpected else (
        "inconclusive" if disconnected or dropped else (
            "as_expected" if f13 == expected else "unexpected"))
    return {"verdict": verdict, "f13_values": f13,
            "other_key_events": other, "dropped_sync": dropped,
            "disconnected": disconnected}


def collect(fd, duration):
    deadline = time.monotonic() + duration
    events = []
    pending = bytearray()
    disconnected = False
    while True:
        left = deadline - time.monotonic()
        if left <= 0:
            break
        if not select.select([fd], [], [], left)[0]:
            break
        try:
            chunk = os.read(fd, EVENT.size * 32)
        except BlockingIOError:
            continue
        except OSError:
            disconnected = True
            break
        if not chunk:
            disconnected = True
            break
        pending.extend(chunk)
        while len(pending) >= EVENT.size:
            _, _, typ, code, value = EVENT.unpack_from(pending)
            events.append((typ, code, value))
            del pending[:EVENT.size]
    return events, disconnected or bool(pending)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="USB sysfs port such as 1-2.3")
    parser.add_argument("--id", required=True, help="expected VID:PID, e.g. cafe:4002")
    parser.add_argument("--mode", required=True, choices=("idle", "triggered"))
    parser.add_argument("--event", help="select one eventN if the interface has several")
    parser.add_argument("--duration", type=float, default=10.0, help="capture seconds")
    parser.add_argument("--usb-root", type=Path, default=Path("/sys/bus/usb/devices"))
    parser.add_argument("--input-root", type=Path, default=Path("/sys/class/input"))
    parser.add_argument("--dev-root", type=Path, default=Path("/dev/input"))
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if not 0 < args.duration <= 60:
        parser.error("--duration must be in (0, 60] seconds")
    try:
        event = select_event(args.usb_root, args.input_root, args.port, args.id,
                             args.event)
        fd = os.open(args.dev_root / event, os.O_RDONLY | os.O_NONBLOCK)
        try:
            events, disconnected = collect(fd, args.duration)
        finally:
            os.close(fd)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    result = {"source": "linux-evdev", "captured_at_utc": datetime.now(timezone.utc).isoformat(),
              "port": args.port, "usb_id": args.id.lower(), "event": event,
              "mode": args.mode, "duration_seconds": args.duration,
              **assess(events, args.mode, disconnected)}
    encoded = json.dumps(result, indent=2, sort_keys=True) + "\n"
    if args.output:
        args.output.write_text(encoded)
    else:
        print(encoded, end="")
    return 0 if result["verdict"] == "as_expected" else 1


if __name__ == "__main__":
    raise SystemExit(main())
