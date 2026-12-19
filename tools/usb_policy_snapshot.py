#!/usr/bin/env python3
"""Read a selected Linux USB device's enumeration and interface bindings."""

import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import re


DEVICE_NAME = re.compile(r"[0-9]+-[0-9]+(?:\.[0-9]+)*\Z")
INTERFACE_NAME = re.compile(r"[0-9]+-[0-9]+(?:\.[0-9]+)*:[0-9]+\.[0-9]+\Z")


def read(path):
    try:
        return path.read_text().strip()
    except FileNotFoundError:
        return None


def driver_name(interface):
    link = interface / "driver"
    return link.resolve().name if link.is_symlink() else None


def snapshot(root, device_name):
    if not DEVICE_NAME.fullmatch(device_name):
        raise ValueError("select one USB port path such as 1-2 or 1-2.3")
    device = root / device_name
    vid = read(device / "idVendor")
    pid = read(device / "idProduct")
    if vid is None or pid is None:
        raise FileNotFoundError(f"USB device {device_name} has no VID/PID in {root}")
    interfaces = []
    for path in sorted(root.glob(device_name + ":*")):
        if not INTERFACE_NAME.fullmatch(path.name):
            continue
        interfaces.append({
            "name": path.name,
            "number": read(path / "bInterfaceNumber"),
            "class": read(path / "bInterfaceClass"),
            "subclass": read(path / "bInterfaceSubClass"),
            "protocol": read(path / "bInterfaceProtocol"),
            "authorized": read(path / "authorized"),
            "driver": driver_name(path),
            "access_observed": None,
        })
    return {
        "source": "linux-sysfs",
        "port": device_name,
        "vid": vid,
        "pid": pid,
        "product": read(device / "product"),
        "busnum": read(device / "busnum"),
        "devnum": read(device / "devnum"),
        "speed_mbps": read(device / "speed"),
        "authorized": read(device / "authorized"),
        "configuration": read(device / "bConfigurationValue"),
        "declared_interfaces": read(device / "bNumInterfaces"),
        "interfaces": interfaces,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("device", help="sysfs port path, for example 1-2.3")
    parser.add_argument("--sysfs-root", type=Path,
                        default=Path("/sys/bus/usb/devices"))
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    result = snapshot(args.sysfs_root, args.device)
    result["captured_at_utc"] = datetime.now(timezone.utc).isoformat()
    encoded = json.dumps(result, indent=2, sort_keys=True) + "\n"
    if args.output:
        args.output.write_text(encoded)
    else:
        print(encoded, end="")


if __name__ == "__main__":
    main()
