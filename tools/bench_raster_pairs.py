#!/usr/bin/env python3
"""Compare `slopstation_bench --path raster` throughput between two builds.

Alternates baseline and candidate runs so host frequency and background load
affect both sides. Reports the median Mpx/s per workload and checks the
specialization floors from platform/build-config.

Stdlib only.
"""

from __future__ import annotations

import argparse
import re
import statistics
import subprocess
import sys
from pathlib import Path

RATE_RE = re.compile(
    r"^raster\s+(.+?):\s+[0-9.]+\s+s\s+[0-9.]+\s+M(?:tris|rect)/s\s+([0-9.]+)\s+Mpx/s",
    re.MULTILINE,
)

# Workload name -> minimum candidate/baseline median ratio.
FLOORS = {
    "textured 4bpp": 1.10,
    "textured 8bpp": 1.10,
    "textured 16bpp": 1.04,
    "gouraud": 0.95,
    "solid rect": 0.95,
}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", required=True, type=Path)
    parser.add_argument("--candidate", required=True, type=Path)
    parser.add_argument("--pairs", type=int, default=5, help="counted alternating pairs (default: 5)")
    parser.add_argument("--warmup", type=int, default=1, help="uncounted warmup pairs (default: 1)")
    parser.add_argument("--no-gate", action="store_true", help="report only; do not enforce floors")
    return parser.parse_args()


def run_once(binary: Path) -> dict[str, float]:
    result = subprocess.run([str(binary), "--path", "raster"], text=True, capture_output=True)
    if result.returncode != 0:
        sys.stderr.write(result.stdout)
        sys.stderr.write(result.stderr)
        raise SystemExit(f"{binary} exited with {result.returncode}")
    values = {match.group(1).strip(): float(match.group(2)) for match in RATE_RE.finditer(result.stdout)}
    if not values:
        sys.stderr.write(result.stdout)
        raise SystemExit(f"could not find raster rates in {binary} output")
    return values


def main() -> int:
    args = parse_args()
    for path in (args.baseline, args.candidate):
        if not path.exists():
            raise SystemExit(f"missing path: {path}")
    if args.pairs < 5:
        print("warning: the spec floor calls for at least five counted pairs", file=sys.stderr)

    for index in range(args.warmup):
        baseline = run_once(args.baseline)
        candidate = run_once(args.candidate)
        print(f"warmup {index + 1}: {baseline} / {candidate}")

    baseline_rates: dict[str, list[float]] = {}
    candidate_rates: dict[str, list[float]] = {}
    for index in range(args.pairs):
        if index % 2 == 0:
            baseline = run_once(args.baseline)
            candidate = run_once(args.candidate)
        else:
            candidate = run_once(args.candidate)
            baseline = run_once(args.baseline)
        for name, value in baseline.items():
            baseline_rates.setdefault(name, []).append(value)
        for name, value in candidate.items():
            candidate_rates.setdefault(name, []).append(value)

    failed = False
    for name in FLOORS:
        if name not in baseline_rates or name not in candidate_rates:
            print(f"FAIL: missing workload {name}", file=sys.stderr)
            failed = True
            continue
        base = statistics.median(baseline_rates[name])
        cand = statistics.median(candidate_rates[name])
        ratio = cand / base
        floor = FLOORS[name]
        state = "PASS" if ratio >= floor else "FAIL"
        if ratio < floor:
            failed = True
        print(
            f"{name:>14}: base {base:8.1f}  cand {cand:8.1f}  ratio {ratio:.3f}x  "
            f"floor {floor:.2f}x  {state}  "
            f"(base {min(baseline_rates[name]):.1f}-{max(baseline_rates[name]):.1f}, "
            f"cand {min(candidate_rates[name]):.1f}-{max(candidate_rates[name]):.1f})"
        )

    if failed:
        if args.no_gate:
            print("REPORT ONLY: one or more raster workloads are below their floor")
            return 0
        print("FAIL: one or more raster workloads missed its floor", file=sys.stderr)
        return 1
    print("PASS: all raster workloads meet their floors")
    return 0


if __name__ == "__main__":
    sys.exit(main())
