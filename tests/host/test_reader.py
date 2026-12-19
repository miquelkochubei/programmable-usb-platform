"""Exercise the CLI over real Linux pseudo-terminals. No connected device required."""

import json
import os
from pathlib import Path
import select
import subprocess
import sys
import termios
import time
import unittest


ROOT = Path(__file__).resolve().parents[2]
READER = ROOT / "tools/usb_status.py"
VERSION = (ROOT / "firmware/stm32/usb/version.txt").read_text().strip()
DEVICE = ROOT / "build/host/test_usb"


class ReaderTest(unittest.TestCase):
    def exchange(self, result, code, modify=lambda data: data, *, version=VERSION,
                 profile="usb-diag"):
        master, slave = os.openpty()
        self.addCleanup(os.close, master)
        self.addCleanup(os.close, slave)
        original = termios.tcgetattr(slave)
        cmd = [sys.executable, READER, os.ttyname(slave), "--expect", version,
               "--timeout", "0.5", "--profile", profile]
        with subprocess.Popen(cmd, stdout=subprocess.PIPE) as reader:
            request = b""
            while len(request) < 17:
                self.assertTrue(select.select([master], [], [], 2)[0], "missing STATUS request")
                request += os.read(master, 64)
            self.assertRegex(request, rb"^\nSTATUS [0-9A-F]{8}\n\Z")
            # Generate the reply through TinyUSB and the actual firmware parser.
            wire = subprocess.run([DEVICE, "--respond"], input=request, timeout=2,
                                  stdout=subprocess.PIPE, check=True).stdout
            self.assertLess(len(wire), 64)
            reply = modify(wire)
            if reply:
                os.write(master, reply[:4])
                time.sleep(0.005)
                os.write(master, reply[4:])
            output, _ = reader.communicate(timeout=2)
        status = json.loads(output)
        self.assertEqual(status["result"], result, status)
        self.assertEqual(reader.returncode, code)
        self.assertEqual(status["token"], request[8:16].decode())
        self.assertEqual(termios.tcgetattr(slave), original)
        return status

    def test_valid(self):
        status = self.exchange("ok", 0)
        self.assertEqual(status["version"], VERSION)
        self.assertEqual(status["stage"], 3)
        self.assertEqual(status["error"], "0x00000000")
        self.assertEqual(status["reset_flags"], "0x0C000000")

    def test_absent(self):
        self.exchange("absent", 2, lambda _: b"")

    def test_truncated(self):
        self.exchange("truncated", 3, lambda wire: wire[:-1])

    def test_invalid(self):
        self.exchange("invalid", 4, lambda _: b"unrelated device\n")
        self.exchange("invalid", 4, lambda _: b"X" * 64)
        self.exchange("invalid", 4, lambda wire: wire.replace(b"0C000000\n", b"0C000001\n"))

    def test_stale(self):
        def stale(wire):
            fields = wire.split(b" ")
            fields[3] = b"FFFFFFFF" if fields[3] != b"FFFFFFFF" else b"00000000"
            return b" ".join(fields)
        self.exchange("stale", 5, stale)

    def test_version(self):
        self.exchange("version_mismatch", 6, version="other")

    def test_boot_error(self):
        self.exchange("boot_error", 7, lambda wire: wire.replace(b" 00000000 ", b" 80000003 "))

    def test_missing_device(self):
        proc = subprocess.run([sys.executable, READER, "/dev/null/invalid"], timeout=2,
                              stdout=subprocess.PIPE, check=False)
        self.assertEqual(proc.returncode, 8)
        self.assertEqual(json.loads(proc.stdout)["result"], "io_error")

    def test_composite_profile(self):
        as_composite = lambda wire: wire.replace(b"usb-diag", b"comp-lab")
        status = self.exchange("ok", 0, as_composite, profile="comp-lab")
        self.assertEqual(status["profile"], "comp-lab")
        status = self.exchange("profile_mismatch", 9, as_composite)
        self.assertEqual(status["received_profile"], "comp-lab")


if __name__ == "__main__":
    if len(sys.argv) > 1 and not sys.argv[1].startswith("-"):
        DEVICE = Path(sys.argv.pop(1))
    unittest.main(verbosity=2)
