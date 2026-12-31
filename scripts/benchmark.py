#!/usr/bin/env python3
"""Run every policy at several worker counts on one job file and compare them."""
import argparse
import csv
import subprocess
import sys
from pathlib import Path

DEFAULT_BINARY = Path(__file__).resolve().parent.parent / "build" / "scheduler"
COLUMNS = {
    "policy": "policy",
    "workers": "workers",
    "makespan_ms": "makespan",
    "throughput_jobs_per_s": "jobs/s",
    "utilization": "util",
    "avg_response_ms": "response",
    "avg_waiting_ms": "waiting",
    "avg_turnaround_ms": "turnaround",
    "steals": "steals",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=DEFAULT_BINARY)
    parser.add_argument("--jobs", help="job file (default: the built-in demo workload)")
    parser.add_argument("--workers", type=int, nargs="+", default=[1, 2, 4, 8])
    parser.add_argument("--quantum", type=int, default=10)
    parser.add_argument("--aging", type=int, default=50)
    parser.add_argument("--queues", choices=["shared", "percore"], default="shared")
    args = parser.parse_args()

    if not args.binary.exists():
        sys.exit(f"{args.binary} not found; build the project first or pass --binary")

    print("".join(f"{title:>12}" for title in COLUMNS.values()))
    for policy in ("fcfs", "rr", "priority", "fair"):
        for workers in args.workers:
            command = [
                str(args.binary), "--csv", "--policy", policy, "--workers", str(workers),
                "--quantum", str(args.quantum), "--aging", str(args.aging),
                "--queues", args.queues,
            ]
            if args.jobs:
                command += ["--jobs", args.jobs]
            run = subprocess.run(command, capture_output=True, text=True)
            if run.returncode != 0:
                sys.exit(run.stderr.strip())
            row = next(csv.DictReader(run.stdout.splitlines()))
            print("".join(f"{row[key]:>12}" for key in COLUMNS), flush=True)


if __name__ == "__main__":
    main()
