#!/usr/bin/env python3
"""Run the real Linux serial master against a scripted sensor on a pseudo-terminal."""

import argparse
import os
import pty
import re
import selectors
import subprocess
import sys
import time
from pathlib import Path


def exercise(master, sensor_fd):
    # Only the poll order matters. No artificial sleep and no assumed Linux boot timestamp.
    polls = []
    expected = [
        "polled unknown normal -",
        "raised fresh alarm 1850",
        "polled fresh alarm 1850",
        "polled fresh alarm 1850",
        "expired stale alarm 1850",
        "unmatched stale alarm 1850",
        "held fresh alarm 1550",
        "out-of-order fresh alarm 1550",
        "polled fresh alarm 1550",
        "cleared fresh normal 500",
    ]
    with selectors.DefaultSelector() as selector:
        selector.register(sensor_fd, selectors.EVENT_READ, "poll")
        selector.register(master.stdout, selectors.EVENT_READ, "trace")
        pending = {"poll": b"", "trace": b""}
        seen = 0
        deadline = time.monotonic() + 12
        while seen < len(expected):
            ready = selector.select(max(0, deadline - time.monotonic()))
            if not ready:
                raise TimeoutError(f"Timeout after {seen} decisions")
            for key, _ in ready:
                chunk = os.read(key.fd, 1024)
                if not chunk:
                    raise RuntimeError("Master exited before the last decision")
                stream = key.data
                pending[stream] += chunk
                while b"\n" in pending[stream]:
                    raw, pending[stream] = pending[stream].split(b"\n", 1)
                    line = raw.decode("ascii")
                    if stream == "trace":
                        if (seen >= len(expected) or not line.startswith(f"V1 {seen + 1} ")
                                or not line.endswith(" | " + expected[seen])):
                            raise ValueError(f"Unexpected decision: {line}")
                        print(line, flush=True)
                        seen += 1
                        continue
                    match = re.fullmatch(r"P ([0-9]+)", line)
                    if not match:
                        raise ValueError(f"Unexpected poll: {line}")
                    poll = match.group(1)
                    polls.append(poll)
                    if len(polls) == 1:
                        os.write(sensor_fd, f"S {poll} 7 42 1850\n".encode("ascii"))
                    elif len(polls) == 4:
                        # Polls 2 and 3 went unanswered. Deliver an old low sample, then
                        # a measurement from the rebooted sensor and its duplicate.
                        reply = f"S {poll} 8 1 1550\n"
                        os.write(sensor_fd, (f"S {polls[1]} 7 43 0\n" + reply * 2).encode("ascii"))
                    elif len(polls) == 5:
                        os.write(sensor_fd, f"S {poll} 8 2 500\n".encode("ascii"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("master", type=Path)
    args = parser.parse_args()
    sensor_fd, serial_fd = pty.openpty()
    try:
        with subprocess.Popen([args.master.resolve(), "--serial", os.ttyname(serial_fd)],
                              stdout=subprocess.PIPE) as master:
            try:
                exercise(master, sensor_fd)
            finally:
                master.terminate()
    finally:
        os.close(serial_fd)
        os.close(sensor_fd)


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, ValueError) as error:
        sys.exit(f"bench_pair: {error}")
