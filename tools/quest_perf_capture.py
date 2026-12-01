#!/usr/bin/env python3
"""Capture and summarise a Quest play session from logcat.

Collects the client's own `Quest perf:` / `Quest SPIKE:` / `Quest perf session:` lines plus the
compositor's `VrApi` lines (stale frames, CPU/GPU levels, temperature, FPS) for N seconds.

  python tools/quest_perf_capture.py --adb <path-to-adb> --serial <serial> --seconds 480 --out build/perf/session.log
  python tools/quest_perf_capture.py --summarize build/perf/session.log
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
import time
from pathlib import Path

PERF = re.compile(r"Quest perf: frames=(\d+) period avg ([\d.]+) max ([\d.]+) ms \(missed>20.8: (\d+)\).*?render-cpu ([\d.]+)/([\d.]+).*?gpu (?:n/a )?([\d.]+)/([\d.]+)")
SESSION = re.compile(r"Quest perf session: frames=(\d+) p50 ([\d.]+) p95 ([\d.]+) p99 ([\d.]+) max ([\d.]+) ms \| >16.7ms (\d+) >20.8ms (\d+) >33ms (\d+)")
VRAPI = re.compile(r"VrApi +\((\d+)\).*FPS=(\d+)/(\d+).*Stale=(\d+).*CPU(\d+)/GPU=(\d+)/(\d+),(\d+)/(\d+)MHz.*Temp=([\d.]+)C")


def capture(adb: str, serial: str, seconds: int, out: Path) -> None:
    out.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run([adb, "-s", serial, "logcat", "-c"], check=False)
    end = time.time() + seconds
    with out.open("w", encoding="utf-8", errors="replace") as handle:
        proc = subprocess.Popen([adb, "-s", serial, "logcat", "-v", "time"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, errors="replace")
        try:
            for line in proc.stdout:  # type: ignore[union-attr]
                if "EntornVGI_quest" in line or "VrApi" in line or "thermal" in line.lower():
                    handle.write(line)
                if time.time() >= end:
                    break
        finally:
            proc.terminate()


def summarize(path: Path) -> str:
    perf, spikes, session, vr, other = [], [], None, [], []
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    pids = {m.group(1) for line in lines if (m := re.search(r"EntornVGI_quest\((\d+)\)", line))}
    for line in lines:
        if (m := PERF.search(line)):
            perf.append(tuple(float(x) for x in m.groups()))
        elif "Quest SPIKE" in line:
            spikes.append(line.split("Quest SPIKE:")[1].strip())
        elif (m := SESSION.search(line)):
            session = tuple(float(x) for x in m.groups())
        elif (m := VRAPI.search(line)):
            values = tuple(float(x) for x in m.groups()[1:])
            (vr if m.group(1) in pids else other).append(values)
    out = [f"windows: {len(perf)} (144 frames each)"]
    if perf:
        out.append(f"worst window period max {max(p[2] for p in perf):.1f} ms; windows with >0 missed frames: {sum(1 for p in perf if p[3] > 0)}; "
                   f"render-cpu avg {sum(p[4] for p in perf)/len(perf):.2f} max {max(p[5] for p in perf):.2f} ms; gpu avg {sum(p[6] for p in perf)/len(perf):.2f} max {max(p[7] for p in perf):.2f} ms")
    if session:
        out.append("session (last): frames=%d p50=%.2f p95=%.2f p99=%.2f max=%.2f | >16.7ms=%d >20.8ms=%d >33ms=%d" % session)
    if vr:
        out.append(f"VrApi samples (game process): {len(vr)}; min FPS {min(v[0] for v in vr):.0f}; stale frames total {sum(v[2] for v in vr):.0f} (max/sample {max(v[2] for v in vr):.0f}); "
                   f"CPU level max {max(v[3] for v in vr):.0f} GPU level max {max(v[4] for v in vr):.0f}; temp {min(v[8] for v in vr):.1f}-{max(v[8] for v in vr):.1f} C")
    if other:
        out.append(f"VrApi samples from OTHER processes (system UI/home, not the game): {len(other)}; stale total {sum(v[2] for v in other):.0f}")
    out.append(f"spike lines (>18 ms): {len(spikes)}")
    out.extend("  " + s for s in spikes[:25])
    return "\n".join(out)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--adb")
    parser.add_argument("--serial")
    parser.add_argument("--seconds", type=int, default=480)
    parser.add_argument("--out", type=Path, default=Path("build/perf/session.log"))
    parser.add_argument("--summarize", type=Path)
    args = parser.parse_args()
    if args.summarize:
        print(summarize(args.summarize))
        return 0
    if not args.adb or not args.serial:
        parser.error("--adb and --serial are required to capture")
    capture(args.adb, args.serial, args.seconds, args.out)
    print(summarize(args.out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
