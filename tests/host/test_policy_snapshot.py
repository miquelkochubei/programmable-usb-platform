"""A denied interface must remain distinct from an absent device or driver."""

from pathlib import Path
import sys
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from usb_policy_snapshot import snapshot  # noqa: E402


def put(directory, key, value):
    (directory / key).write_text(value + "\n")


with TemporaryDirectory() as temp:
    root = Path(temp)
    device = root / "1-2.3"
    device.mkdir()
    for key, value in {"idVendor": "cafe", "idProduct": "4003", "authorized": "1",
                       "bNumInterfaces": " 3", "speed": "480", "busnum": "1",
                       "devnum": "7", "bConfigurationValue": "1"}.items():
        put(device, key, value)
    drivers = root / "drivers"
    (drivers / "cdc_acm").mkdir(parents=True)
    for number, usb_class, authorized, driver in (
        (0, "02", "1", "cdc_acm"), (1, "0a", "1", "cdc_acm"),
        (2, "03", "0", None)):
        interface = root / f"1-2.3:1.{number}"
        interface.mkdir()
        put(interface, "bInterfaceNumber", f"{number:02x}")
        put(interface, "bInterfaceClass", usb_class)
        put(interface, "authorized", authorized)
        if driver:
            (interface / "driver").symlink_to(drivers / driver)
    data = snapshot(root, "1-2.3")
    assert data["vid"] == "cafe" and data["speed_mbps"] == "480"
    assert data["declared_interfaces"] == "3" and len(data["interfaces"]) == 3
    assert [item["driver"] for item in data["interfaces"]] == ["cdc_acm", "cdc_acm", None]
    assert data["interfaces"][2]["authorized"] == "0"
    assert all(item["access_observed"] is None for item in data["interfaces"])
    (root / "1-2.3:1.2" / "authorized").unlink()
    assert snapshot(root, "1-2.3")["interfaces"][2]["authorized"] is None
    try:
        snapshot(root, "../1-2.3")
    except ValueError:
        pass
    else:
        raise AssertionError("unexpected path traversal accepted")
    try:
        snapshot(root, "1-4")
    except FileNotFoundError:
        pass
    else:
        raise AssertionError("missing device accepted")
print("snapshot keeps authorization, driver binding and observed access separate")
