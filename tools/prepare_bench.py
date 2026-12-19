#!/usr/bin/env python3
"""Rebuild, compare and package the REV0 lab images without accessing hardware."""

import argparse
import hashlib
import os
from pathlib import Path
import platform
import shlex
import shutil
import subprocess
import sys
import tempfile
import zipfile


ROOT = Path(__file__).resolve().parents[1]
IMAGES = ("minimal", "io-diag", "nor-diag", "usb-diag", "hid-lab", "composite-lab", "msc-lab")


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(*args, cwd=ROOT, **env):
    proc = subprocess.run(args, cwd=cwd,
                          env={**os.environ, "PYTHONDONTWRITEBYTECODE": "1", **env},
                          text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if proc.returncode:
        raise SystemExit(proc.stdout + f"\nFailed: {shlex.join(map(str, args))}")
    return proc.stdout


def snapshot(kit):
    """Keep the exact build inputs with the images, including uncommitted edits."""
    vendor = ROOT / "third_party"
    run("sha256sum", "--strict", "-c", "SHA256SUMS", cwd=vendor)
    files = [vendor / line.split("  ", 1)[1] for line in (vendor / "SHA256SUMS").read_text().splitlines()]
    for pattern in (
        "CMakeLists.txt", "cmake/*.cmake", "third_party/README.md", "third_party/SHA256SUMS",
        "firmware/stm32/app/*.[ch]", "firmware/stm32/bsp/*.[chS]", "firmware/stm32/bsp/*.ld",
        "firmware/stm32/storage/*.[ch]", "firmware/common/*.[ch]",
        "firmware/stm32/usb/*.[ch]", "firmware/stm32/usb/version.txt", "tests/arm/*.py",
        "tests/host/*.c", "tests/host/*.py", "tools/check.sh", "tools/usb_status.py",
        "tools/usb_policy_snapshot.py", "tools/hid_event_probe.py",
        "tools/hil_preflight.py", "tests/hil/run-template.md", "tests/fixtures/*.json",
        "tools/run_record.py",
    ):
        files.extend(ROOT.glob(pattern))
    for source in files:
        target = kit / source.relative_to(ROOT)
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)
    guide = (ROOT / "docs/bench.md").read_text()
    (kit / "README.md").write_text(
        guide.replace("[the read-only NOR probe](nor-diag.md)", "the read-only NOR probe")
        .replace("[F13 receiver](hid-lab.md)", "F13 receiver")
        .replace("[security experiment](security-research.md#first-attack-mechanism-an-extra-function-inside-a-composite-device)",
                 "security experiment")
        .replace("[MSC fixture](msc-lab.md)", "MSC fixture"))


def prepare(kit, work, emulate):
    print("Checking dependencies and copying firmware sources...", flush=True)
    snapshot(kit)
    version = (kit / "firmware/stm32/usb/version.txt").read_text().strip()
    vid = os.environ.get("USB_VID") or "0xCAFE"
    pid = os.environ.get("USB_PID")
    matched = os.environ.get("MATCH_CDC_IDENTITY") == "1"
    info = [
        "REV0 STM32U5A5RJT6 software kit, lab use only. No physical validation.",
        "Equipment, pad orientation, boot options and power limits pending.",
        "minimal phase 03 (identify by SHA-256, no embedded version)",
        "io-diag (identify by SHA-256, SWD only, drives LED outputs)",
        "nor-diag (identify by SHA-256, SWD only, reads JEDEC ID and 16 bytes)",
        f"usb-diag {version} VID/PID {vid}/{pid or '0x4001'}",
        f"hid-lab VID/PID {vid}/{pid or '0x4002'}",
        f"composite-lab {version} VID/PID {vid}/{pid or ('0x4001' if matched else '0x4003')}"
        + (" (matched CDC identity)" if matched else ""),
        f"msc-lab VID/PID {vid}/{pid or '0x4004'}; synthetic read-only FAT12, no NOR",
        f"Python {platform.python_version()}",
    ]
    for tool in ("cmake", "ninja", "arm-none-eabi-gcc", "arm-none-eabi-ld"):
        version_line = run(tool, "--version").splitlines()[0]
        info.append(f"Ninja {version_line}" if tool == "ninja" else version_line)

    # Build the snapshot itself so stale caches and files outside the kit cannot supply inputs.
    log = []
    for name in ("first", "second"):
        print(f"Running host tests and all ARM builds ({name})...", flush=True)
        log.append(run("bash", "tools/check.sh", cwd=kit, BUILD_ROOT=str(work / name)))
    cache = (work / "first/host/CMakeCache.txt").read_text().splitlines()
    compiler = next(line.split("=", 1)[1] for line in cache if line.startswith("CMAKE_C_COMPILER:"))
    info.append(run(compiler, "--version").splitlines()[0])
    images = kit / "images"
    images.mkdir()
    if emulate:
        import unicorn
        info.append(f"Unicorn {unicorn.__version__}, synthetic inputs only")
    else:
        info.append("ARM execution skipped (pass --emulate with Unicorn installed)")
    for image in IMAGES:
        source = work / "first" / image
        binary = source / f"{image}.bin"
        if binary.read_bytes() != (work / "second" / image / binary.name).read_bytes():
            raise SystemExit(f"{image} differs between clean builds")
        for ext in ("bin", "elf", "map"):
            shutil.copy2(source / f"{image}.{ext}", images)
        info.append(f"{image}.bin  {binary.stat().st_size} bytes, two identical builds  {digest(binary)}")
        args = ["--emulate"] if emulate else []
        log.append(run(sys.executable, "-B", "tests/arm/check_image.py", source,
                       "--image", image, *args, cwd=kit))
    (kit / "BUILD.txt").write_text("\n".join(info) + "\n")
    report = "\n".join(log).replace(str(work), "<build>").replace(str(Path.home()), "~")
    (kit / "checks.log").write_text(report)
    print("\n".join(info))


def archive(kit, output):
    sums = "".join(f"{digest(p)}  {p.relative_to(kit)}\n"
                   for p in sorted(kit.rglob("*")) if p.is_file())
    manifest = kit / "SHA256SUMS"
    manifest.write_text(sums)
    run("sha256sum", "--strict", "-c", manifest.name, cwd=kit)
    name = "rev0-" + digest(manifest)[:12]
    output.mkdir(parents=True, exist_ok=True)
    destination = output / f"{name}.zip"
    with zipfile.ZipFile(destination, "x", zipfile.ZIP_DEFLATED) as bundle:
        for path in sorted(kit.rglob("*")):
            if path.is_file():
                bundle.write(path, Path(name) / path.relative_to(kit))
    with zipfile.ZipFile(destination) as bundle:
        bundle.extractall(kit.parent / "verify")
    run("sha256sum", "--strict", "-c", manifest.name, cwd=kit.parent / "verify" / name)
    print(f"Verified extracted kit: {destination}\nSHA-256 {digest(destination)}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--emulate", action="store_true", help="also run each image under Unicorn")
    parser.add_argument("--output", type=Path, default=ROOT / "build/bench")
    options = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="rev0-") as directory:
        workdir = Path(directory)
        prepare(workdir / "kit", workdir, options.emulate)
        archive(workdir / "kit", options.output)
