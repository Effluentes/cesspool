#!/usr/bin/env python3
"""Validate a complete bench console capture and extract its deterministic trace."""

import argparse
import json
import re
import subprocess
import tempfile
from pathlib import Path


def collect(source, output):
    latency = []
    pending = None
    polls = accepted = rejected = events = 0
    first = last = recovery = None
    recovery_times = []
    for line in source:
        if match := re.search(r"delivery=(\d+) latencyUs=(\d+)", line):
            if pending is not None:
                raise ValueError("Multiple deliveries without a trace")
            pending = tuple(map(int, match.groups()))
        if not line.startswith("V1 "):
            continue
        record, result = line.strip().split(" | ")
        _, index, kind, time, *_ = record.split()
        reason, quality, _, _ = result.split()
        events += 1
        if int(index) != events:
            raise ValueError(f"Expected event {events}, got {index}; check drops or reboot")
        last = int(time)
        if first is None:
            first = last
        if kind == "P":
            polls += 1
        elif kind == "S":
            if pending is None or pending[0] != events:
                raise ValueError(f"Missing latency for delivery {events}")
            latency.append(pending[1])
            pending = None
            if reason in {"held", "raised", "cleared"}:
                accepted += 1
            else:
                rejected += 1
        if quality == "stale" and recovery is None:
            recovery = last
        elif quality == "fresh" and recovery is not None:
            recovery_times.append(last - recovery)
            recovery = None
        output.write(line.strip() + "\n")
    if pending is not None or not latency or not polls:
        raise ValueError("Incomplete capture or no timed sample")
    latency.sort()
    return {
        "duration_ms": last - first,
        "poll_events": polls,
        "accepted": accepted,
        "rejected_by_policy": rejected,
        "polls_without_accepted_reply_in_capture": polls - accepted,
        "submission_to_decision_us": {
            f"p{p}": latency[(len(latency) * p - 1) // 100] for p in (50, 99)
        },
        "stale_to_fresh_ms": recovery_times,
        "still_stale": recovery is not None,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    parser.add_argument("trace", type=Path)
    parser.add_argument("--master", type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        trace = Path(directory) / "capture.trace"
        with args.capture.open(encoding="utf-8", errors="replace") as source, trace.open("w") as output:
            report = collect(source, output)
        subprocess.run([args.master.resolve(), "--verify", trace], check=True, stdout=subprocess.DEVNULL)
        with args.trace.open("xb") as output:
            output.write(trace.read_bytes())
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
