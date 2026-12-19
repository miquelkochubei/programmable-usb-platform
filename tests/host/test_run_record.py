import json
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(root / "tools"))
import run_record

with tempfile.TemporaryDirectory() as directory:
    sysroot = Path(directory) / "sys"
    usb = sysroot / "devices/usb1/1-2"
    tty = usb / "1-2:1.0/tty/ttyACM9"
    tty.mkdir(parents=True)
    for name, value in {"idVendor": "cafe", "idProduct": "4001", "busnum": "1",
                        "devnum": "7", "speed": "480"}.items():
        (usb / name).write_text(value + "\n")
    link = sysroot / "class/tty/ttyACM9/device"
    link.parent.mkdir(parents=True)
    link.symlink_to(tty, target_is_directory=True)
    metadata = run_record.usb_metadata("/dev/ttyACM9", sysroot)
    assert metadata["found"] and metadata["speed_mbps"] == "480"
    assert metadata["vendor_id"] == "cafe" and metadata["device_number"] == 7
    assert not run_record.usb_metadata("/dev/ttyACM8", sysroot)["found"]
    (usb / "speed").unlink()
    assert not run_record.usb_metadata("/dev/ttyACM9", sysroot)["found"]
    proof = Path(directory) / "power.txt"
    proof.write_text("synthetic power-off note\n")
    assert run_record.file_sha256(proof) == hashlib.sha256(proof.read_bytes()).hexdigest()
    trial = {"mode": "cold", "result": "ok", "unit": "sample",
             "image_sha256": "0" * 64, "power_off_evidence": str(proof),
             "usb": {"found": False}}
    assert run_record.summarize([trial], "physical")["summary"]["physical_cold_successes"] == 0
    trial["usb"] = metadata
    assert run_record.summarize([trial], "physical")["summary"]["physical_cold_successes"] == 1

with tempfile.TemporaryDirectory() as directory:
    output = Path(directory) / "report.json"
    command = [sys.executable, str(root / "tools/run_record.py"), "--dry-run",
               str(root / "tests/fixtures/run-synthetic.json"), "--output", str(output)]
    subprocess.run(command, check=True, capture_output=True, text=True)
    report = json.loads(output.read_text())
    assert report["source"] == "synthetic"
    assert report["summary"] == {"trials": 4, "cold_with_evidence_and_ok": 1,
                                  "warm_queries": 1, "failures": 2,
                                  "physical_cold_successes": 0}
    bad = Path(directory) / "bad.json"
    bad.write_text('[{"mode":"cold","result":"ok"}]')
    command[command.index(str(root / "tests/fixtures/run-synthetic.json"))] = str(bad)
    outcome = subprocess.run(command, capture_output=True, text=True)
    assert outcome.returncode == 2 and "missing trial fields" in outcome.stderr
print("run recorder: synthetic successes, warm queries and failures retained")
