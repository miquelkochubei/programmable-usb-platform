"""A run record needs a complete, untampered kit and starts unapproved."""

import hashlib
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from hil_preflight import IMAGES, prepare  # noqa: E402


def add(kit, name, content):
    path = kit / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(content)


with TemporaryDirectory() as temp:
    root = Path(temp)
    kit = root / "kit"
    kit.mkdir()
    add(kit, "BUILD.txt", b"fixture\n")
    add(kit, "checks.log", b"synthetic\n")
    add(kit, "tests/hil/run-template.md", b"# Run\n")
    for image in IMAGES:
        for extension in ("elf", "bin", "map"):
            add(kit, f"images/{image}.{extension}", (image + extension).encode())
    rows = []
    for path in sorted(p for p in kit.rglob("*") if p.is_file()):
        rows.append(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.relative_to(kit)}\n")
    (kit / "SHA256SUMS").write_text("".join(rows))
    run = root / "run"
    record = prepare(kit, run)
    assert record["hardware_checked"] is False
    assert record["equipment_and_limits_approved"] is False
    assert len(record["images_sha256"]) == len(IMAGES)
    assert (run / "RUN.md").read_text() == "# Run\n"
    try:
        prepare(kit, run)
    except FileExistsError:
        pass
    else:
        raise AssertionError("existing run directory was overwritten")
    (kit / "images/msc-lab.bin").write_bytes(b"tampered")
    try:
        prepare(kit, root / "tampered")
    except ValueError:
        pass
    else:
        raise AssertionError("modified image accepted")
    rows[0] = rows[0].split("  ", 1)[0] + "  ../escape\n"
    (kit / "SHA256SUMS").write_text("".join(rows))
    try:
        prepare(kit, root / "traversal")
    except ValueError:
        pass
    else:
        raise AssertionError("manifest traversal accepted")
print("preflight rejects tampered kits and opens an unapproved run record")
