#!/usr/bin/env python3
"""Read a single REV0 CDC-ACM report from an explicitly selected Linux tty."""

import argparse
import errno
import fcntl
import json
import math
import os
import re
import secrets
import select
import struct
import termios
import time
import tty


LINE = re.compile(rb"REV0 (usb-diag|comp-lab) ([0-9A-Za-z.-]{1,13}) ([0-9A-F]{8})"
                  rb" ([0-9A-F]{8}) ([0-9A-F]{8}) ([0-9A-F]{8})\n")
EXIT = {"ok": 0, "absent": 2, "truncated": 3, "invalid": 4, "stale": 5,
        "version_mismatch": 6, "boot_error": 7, "io_error": 8,
        "profile_mismatch": 9}


def decode(line, token, expected, profile="usb-diag"):
    match = LINE.fullmatch(line)
    if not match:
        return {"result": "invalid", "raw_hex": line.hex()}
    received_profile, version, received, stage, error, flags = (
        part.decode("ascii") for part in match.groups())
    if received_profile != profile:
        return {"result": "profile_mismatch", "received_profile": received_profile}
    if received != token:
        return {"result": "stale", "received": received}
    status = {"version": version, "stage": int(stage, 16), "error": f"0x{error}",
              "reset_flags": f"0x{flags}"}
    if int(flags, 16) & 0x01FFFFFF:
        result = "invalid"
    elif expected and version != expected:
        result = "version_mismatch"
    elif status["stage"] != 3 or int(error, 16):
        result = "boot_error"
    else:
        result = "ok"
    return {"result": result, "profile": received_profile, **status}


def exchange(fd, token, expected, timeout, profile="usb-diag"):
    deadline = time.monotonic() + timeout
    # The leading LF discards any partial request left by an earlier open.
    request = f"\nSTATUS {token}\n".encode("ascii")
    while request:
        left = deadline - time.monotonic()
        if left <= 0 or not select.select([], [fd], [], left)[1]:
            raise TimeoutError("timeout writing request")
        try:
            count = os.write(fd, request)
        except BlockingIOError:
            continue
        if not count:
            raise OSError("short write")
        request = request[count:]

    reply = bytearray()
    while len(reply) < 64:
        left = deadline - time.monotonic()
        if left <= 0 or not select.select([fd], [], [], left)[0]:
            if reply:
                return {"result": "truncated", "raw_hex": reply.hex()}
            return {"result": "absent"}
        try:
            chunk = os.read(fd, 64 - len(reply))
        except BlockingIOError:
            continue
        if not chunk:
            raise OSError("device disconnected")
        reply.extend(chunk)
        if b"\n" in chunk:
            return decode(bytes(reply), token, expected, profile)
    return {"result": "invalid", "raw_hex": reply.hex()}


def query(device, token, expected, timeout, profile="usb-diag"):
    fd = os.open(device, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    try:
        original = termios.tcgetattr(fd)
        try:
            tty.setraw(fd, termios.TCSANOW)
            try:
                fcntl.ioctl(fd, termios.TIOCMBIS, struct.pack("i", termios.TIOCM_DTR))
            except OSError as exc:
                if exc.errno != errno.ENOTTY:  # Pseudo-terminals lack modem control.
                    raise
            termios.tcflush(fd, termios.TCIFLUSH)
            return exchange(fd, token, expected, timeout, profile)
        finally:
            termios.tcsetattr(fd, termios.TCSANOW, original)
    finally:
        os.close(fd)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("device", help="e.g. /dev/ttyACM0, after checking its USB parent")
    parser.add_argument("--timeout", type=float, default=2.0, help="seconds for one exchange")
    parser.add_argument("--expect", help="require an exact firmware version")
    parser.add_argument("--profile", choices=("usb-diag", "comp-lab"),
                        default="usb-diag", help="expected CDC firmware profile")
    args = parser.parse_args()
    if not math.isfinite(args.timeout) or not 0 < args.timeout <= 60:
        parser.error("--timeout must be in (0, 60] seconds")
    token = secrets.token_hex(4).upper()
    try:
        result = query(args.device, token, args.expect, args.timeout, args.profile)
    except (OSError, termios.error) as exc:
        result = {"result": "io_error", "detail": str(exc)}
    print(json.dumps({"device": args.device, "token": token, **result}, sort_keys=True))
    return EXIT[result["result"]]


if __name__ == "__main__":
    raise SystemExit(main())
