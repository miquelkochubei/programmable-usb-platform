#!/usr/bin/env python3
"""Record a synthetic rehearsal or one explicitly selected REV0 USB query."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import secrets
import sys

import usb_status


def usb_metadata(tty, sys_root=Path("/sys")):
    """Resolve the selected tty to one USB device, or report why it failed."""
    link = sys_root / "class" / "tty" / Path(tty).name / "device"
    if not link.exists():
        return {"found": False, "reason": "tty absent from sysfs"}
    device = link.resolve()
    for parent in (device, *device.parents):
        names = ("idVendor", "idProduct", "busnum", "devnum", "speed")
        if not all((parent / name).is_file() for name in names):
            continue
        try:
            fields = {name: (parent / name).read_text().strip() for name in names}
            if any(not value for value in fields.values()):
                break
            return {"found": True, "sysfs_device": str(parent),
                    "vendor_id": fields["idVendor"],
                    "product_id": fields["idProduct"],
                    "bus_number": int(fields["busnum"]),
                    "device_number": int(fields["devnum"]),
                    "speed_mbps": fields["speed"]}
        except (OSError, ValueError):
            break
    return {"found": False, "reason": "USB parent or attributes unavailable"}


def file_sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def validate(trial):
    required = {"mode", "result", "unit", "image_sha256"}
    if required - trial.keys():
        raise ValueError(f"missing trial fields: {sorted(required - trial.keys())}")
    if trial["mode"] not in ("cold", "warm"):
        raise ValueError("mode must be cold or warm")
    if trial["result"] not in usb_status.EXIT:
        raise ValueError("unknown USB result")
    if len(trial["image_sha256"]) != 64 or any(
        char not in "0123456789abcdef" for char in trial["image_sha256"].lower()
    ):
        raise ValueError("image_sha256 must be a 64-digit hex digest")
    if trial["mode"] == "cold" and trial.get("power_off_evidence"):
        return trial["result"] == "ok"
    return False


def summarize(trials, source):
    qualified = [trial for trial in trials if validate(trial) and
                 (source == "synthetic" or trial.get("usb", {}).get("found"))]
    return {
        "source": source,
        "trials": trials,
        "summary": {
            "trials": len(trials),
            "cold_with_evidence_and_ok": len(qualified),
            "warm_queries": sum(t["mode"] == "warm" for t in trials),
            "failures": sum(t["result"] != "ok" for t in trials),
            "physical_cold_successes": len(qualified) if source == "physical" else 0,
        },
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--dry-run", type=Path, help="synthetic trial JSON")
    source.add_argument("--device", help="explicit CDC tty for one physical query")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--unit")
    parser.add_argument("--image", type=Path, help="exact programmed BIN for hashing")
    parser.add_argument("--expect", help="expected USB diagnostic version")
    parser.add_argument("--profile", choices=("usb-diag", "comp-lab"), default="usb-diag")
    parser.add_argument("--mode", choices=("cold", "warm"))
    parser.add_argument("--power-off-evidence", help="operator log path for a cold trial")
    parser.add_argument("--host-log", type=Path, help="saved kernel or policy log for this trial")
    args = parser.parse_args()
    try:
        if args.dry_run:
            if any((args.unit, args.image, args.expect, args.mode,
                    args.power_off_evidence, args.host_log)):
                parser.error("physical query options cannot accompany --dry-run")
            trials = json.loads(args.dry_run.read_text())
            if not isinstance(trials, list):
                raise ValueError("synthetic file must contain a list of trials")
            result = summarize(trials, "synthetic")
        else:
            if not all((args.unit, args.image, args.expect, args.mode)):
                parser.error("--unit, --image, --expect and --mode are required with --device")
            if args.mode == "cold" and not args.power_off_evidence:
                parser.error("a cold trial needs --power-off-evidence")
            if args.power_off_evidence and not Path(args.power_off_evidence).is_file():
                parser.error("power-off evidence file does not exist")
            if args.host_log and not args.host_log.is_file():
                parser.error("host log file does not exist")
            token = secrets.token_hex(4).upper()
            usb = usb_metadata(args.device)
            try:
                query = usb_status.query(args.device, token, args.expect, 2.0,
                                         args.profile)
            except OSError as error:
                query = {"result": "io_error", "detail": str(error)}
            trial = {
                "utc": datetime.now(timezone.utc).isoformat(),
                "unit": args.unit,
                "image_sha256": hashlib.sha256(args.image.read_bytes()).hexdigest(),
                "mode": args.mode,
                "power_off_evidence": args.power_off_evidence,
                "power_off_evidence_sha256": (
                    file_sha256(args.power_off_evidence) if args.power_off_evidence else None),
                "host_log": str(args.host_log) if args.host_log else None,
                "host_log_sha256": file_sha256(args.host_log) if args.host_log else None,
                "device": args.device,
                "usb": usb,
                "token": token,
                **query,
            }
            result = summarize([trial], "physical")
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(result, indent=2, sort_keys=True) + "\n")
        print(json.dumps(result["summary"], sort_keys=True))
        return 0
    except (ValueError, OSError, json.JSONDecodeError) as error:
        print(f"run_record: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
