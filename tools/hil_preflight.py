#!/usr/bin/env python3
"""Verify an extracted bench kit and open a board run record; touch no hardware."""

import argparse
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import re
import shutil
import sys


IMAGES = ("minimal", "io-diag", "nor-diag", "usb-diag", "hid-lab",
          "composite-lab", "msc-lab")
HEX = re.compile(r"[0-9a-f]{64}\Z")


def sha256(path):
    h = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def verify_kit(kit):
    kit = kit.resolve()
    manifest = kit / "SHA256SUMS"
    if not manifest.is_file() or manifest.is_symlink():
        raise ValueError("kit SHA256SUMS is missing or is a symlink")
    expected = {}
    for line in manifest.read_text().splitlines():
        digest, separator, name = line.partition("  ")
        relative = Path(name)
        if not HEX.fullmatch(digest) or not separator or not name or \
                relative.is_absolute() or ".." in relative.parts or \
                relative.as_posix() != name or name in expected:
            raise ValueError("invalid or duplicate kit manifest entry")
        expected[name] = digest
    entries = list(kit.rglob("*"))
    if any(p.is_symlink() for p in entries):
        raise ValueError("kit contains a symlink")
    actual = {p.relative_to(kit).as_posix() for p in entries if p.is_file()}
    if actual != set(expected) | {"SHA256SUMS"}:
        raise ValueError("kit files differ from SHA256SUMS")
    for name, digest in expected.items():
        path = kit / name
        if path.is_symlink() or not path.is_file() or sha256(path) != digest:
            raise ValueError(f"kit checksum failed: {name}")
    required = {"BUILD.txt", "checks.log", "tests/hil/run-template.md"}
    required.update(f"images/{image}.{extension}" for image in IMAGES
                    for extension in ("elf", "bin", "map"))
    if required - expected.keys():
        raise ValueError(f"kit missing required files: {sorted(required - expected.keys())}")
    return kit, {image: expected[f"images/{image}.bin"] for image in IMAGES}


def prepare(kit, output):
    kit, images = verify_kit(kit)
    output = output.resolve()
    if kit == output or kit in output.parents:
        raise ValueError("run directory must be outside the extracted kit")
    output.mkdir(parents=True, exist_ok=False)
    shutil.copy2(kit / "tests/hil/run-template.md", output / "RUN.md")
    record = {
        "source": "kit-preflight",
        "prepared_at_utc": datetime.now(timezone.utc).isoformat(),
        "kit_path": str(kit),
        "kit_manifest_sha256": sha256(kit / "SHA256SUMS"),
        "images_sha256": images,
        "hardware_checked": False,
        "unit": None,
        "equipment_and_limits_approved": False,
    }
    (output / "preflight.json").write_text(json.dumps(record, indent=2, sort_keys=True) + "\n")
    return record


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--kit", type=Path, required=True, help="extracted kit root")
    parser.add_argument("--output", type=Path, required=True, help="new run directory")
    args = parser.parse_args()
    try:
        record = prepare(args.kit, args.output)
    except (OSError, UnicodeError, ValueError) as error:
        print(f"hil_preflight: {error}", file=sys.stderr)
        return 2
    print(json.dumps({"output": str(args.output), "kit_manifest_sha256":
                      record["kit_manifest_sha256"], "hardware_checked": False},
                     sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
