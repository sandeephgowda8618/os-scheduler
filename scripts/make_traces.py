#!/usr/bin/env python3
"""Record the runs shown by the timeline viewer into docs/index.html."""
import json
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BINARY = ROOT / "build" / "scheduler"
EXAMPLES = ROOT / "examples"
PAGE = ROOT / "docs" / "index.html"
START = '<script id="recorded" type="application/json">'
END = "</script><!-- recorded -->"

WORKLOADS = [
    {
        "id": "interactive",
        "name": "Batch vs interactive",
        "description": "P1 and P2 are long batch jobs. P3 to P5 use the CPU briefly, then wait for I/O. One core.",
        "args": ["--workers", "1", "--jobs", EXAMPLES / "interactive.csv"],
    },
    {
        "id": "mixed",
        "name": "Mixed priorities",
        "description": "Eight jobs with priorities from 0 (highest) to 8, arriving over 80 ms. Two cores.",
        "args": ["--workers", "2"],
    },
    {
        "id": "uneven",
        "name": "Uneven load",
        "description": "Two long jobs and six short ones. With per-core queues, idle cores must steal work. Four cores.",
        "args": ["--workers", "4", "--jobs", EXAMPLES / "uneven.csv"],
    },
    {
        "id": "programs",
        "name": "Real programs",
        "description": "Actual processes, paused and resumed with signals. Two cores.",
        "args": ["--workers", "2", "--commands", EXAMPLES / "programs.txt"],
    },
]


def record(args, policy, queues):
    command = [BINARY, "--json", "--policy", policy, "--queues", queues, *args]
    run = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, check=True)
    return json.loads(run.stdout)


def main():
    workloads = []
    for workload in WORKLOADS:
        runs = [
            record(workload["args"], policy, queues)
            for queues in ("shared", "percore")
            for policy in ("fcfs", "rr", "priority", "fair")
        ]
        workloads.append({key: workload[key] for key in ("id", "name", "description")} | {"runs": runs})
    # The page embeds its data so that it still works when downloaded on its own.
    # Escaping "<" keeps the data from ending the <script> element early.
    data = json.dumps(workloads, separators=(",", ":")).replace("<", "\\u003c")
    page = PAGE.read_text()
    before, rest = page.split(START)
    _, after = rest.split(END)
    PAGE.write_text(f"{before}{START}{data}{END}{after}")
    print(f"Updated {PAGE}")


if __name__ == "__main__":
    main()
