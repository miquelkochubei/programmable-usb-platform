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
    qualified = [trial for trial in trials if validate(trial)]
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
    parser.add_argument("--mode", choices=("cold", "warm"))
    parser.add_argument("--power-off-evidence", help="operator log path for a cold trial")
    args = parser.parse_args()
    try:
        if args.dry_run:
            if any((args.unit, args.image, args.expect, args.mode, args.power_off_evidence)):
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
            token = secrets.token_hex(4).upper()
            try:
                query = usb_status.query(args.device, token, args.expect, 2.0)
            except OSError as error:
                query = {"result": "io_error", "detail": str(error)}
            trial = {
                "utc": datetime.now(timezone.utc).isoformat(),
                "unit": args.unit,
                "image_sha256": hashlib.sha256(args.image.read_bytes()).hexdigest(),
                "mode": args.mode,
                "power_off_evidence": args.power_off_evidence,
                "device": args.device,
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
