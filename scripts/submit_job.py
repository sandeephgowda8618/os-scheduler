#!/usr/bin/env python3
"""Add jobs to a CSV job file that `scheduler --jobs FILE` can run.

  submit_job.py jobs.csv add --priority 2 --burst 50 --arrival 10
  submit_job.py jobs.csv add --priority 0 --burst 40 --io-every 5 --io-wait 30
  submit_job.py jobs.csv random --count 20 --seed 1
"""
import argparse
import csv
import random
from pathlib import Path

FIELDS = ["pid", "priority", "burst", "arrival", "io_every", "io_wait"]


def at_least(minimum):
    def parse(text):
        value = int(text)
        if value < minimum:
            raise argparse.ArgumentTypeError(f"must be at least {minimum}")
        return value

    return parse


def next_pid(path):
    if not path.exists():
        return 1
    pids = [0]
    with path.open(newline="") as file:
        for row in csv.reader(file):
            if row and row[0].strip().isdigit():
                pids.append(int(row[0]))
    return max(pids) + 1


def append_jobs(path, jobs):
    """Append tuples of every field but the pid, assigning pids in order."""
    pid = next_pid(path)
    text = path.read_text() if path.exists() else ""
    with path.open("a", newline="") as file:
        if text and not text.endswith("\n"):
            file.write("\n")
        writer = csv.writer(file, lineterminator="\n")
        if not text:
            writer.writerow(FIELDS)
        for offset, job in enumerate(jobs):
            writer.writerow([pid + offset, *job])
    return pid


def main():
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    parser.add_argument("file", type=Path, help="job file; created if missing")
    commands = parser.add_subparsers(dest="command", required=True)

    add = commands.add_parser("add", help="add one job")
    add.add_argument("--priority", type=at_least(0), required=True, help="0 is the highest")
    add.add_argument("--burst", type=at_least(1), required=True, help="CPU time in ms")
    add.add_argument("--arrival", type=at_least(0), default=0, help="ms after the start")
    add.add_argument("--io-every", type=at_least(1), default=0, help="CPU ms between I/O requests")
    add.add_argument("--io-wait", type=at_least(1), default=0, help="ms each request blocks for")

    rand = commands.add_parser("random", help="add randomly generated jobs")
    rand.add_argument("--count", type=at_least(1), default=20)
    rand.add_argument("--max-priority", type=at_least(0), default=9)
    rand.add_argument("--max-burst", type=at_least(1), default=100)
    rand.add_argument("--max-arrival", type=at_least(0), default=200)
    rand.add_argument("--seed", type=int, help="makes the jobs reproducible")

    args = parser.parse_args()
    if args.command == "add":
        if bool(args.io_every) != bool(args.io_wait):
            parser.error("--io-every and --io-wait must be used together")
        jobs = [(args.priority, args.burst, args.arrival, args.io_every, args.io_wait)]
    else:
        rng = random.Random(args.seed)
        jobs = [
            (
                rng.randint(0, args.max_priority),
                rng.randint(1, args.max_burst),
                rng.randint(0, args.max_arrival),
                0,
                0,
            )
            for _ in range(args.count)
        ]

    first = append_jobs(args.file, jobs)
    last = first + len(jobs) - 1
    pids = f"pid {first}" if first == last else f"pids {first}-{last}"
    print(f"Added {len(jobs)} job(s) to {args.file} ({pids})")


if __name__ == "__main__":
    main()
