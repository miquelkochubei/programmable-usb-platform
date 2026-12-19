import json
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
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
