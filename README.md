# Multithreaded Linux Task Scheduler

A user-space simulation of an operating system's task scheduler, written in C++17.
Each worker thread acts as one CPU core. The workers share a ready queue and run
jobs in real time under a choice of scheduling policies.

## Features

- **Multithreaded workers**: a pool of `std::thread`s sharing one ready queue,
  synchronized with a mutex and a condition variable
- **Policies**: first come first served, round robin, and priority with
  preemption at time-slice boundaries
- **Aging**, so low-priority jobs cannot starve
- **Metrics**: throughput, utilization, and response, waiting and turnaround times
- **Unit tests** with GoogleTest, plus job-generation and benchmark scripts

[design.md](design.md) explains how it works and what it leaves out.

## Build and test

Requires CMake 3.14+ and a C++17 compiler. If GoogleTest is not installed, CMake
downloads it; pass `-DBUILD_TESTING=OFF` to skip the tests.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## Run

```sh
./build/scheduler                                  # demo workload
./build/scheduler --policy rr --workers 2 --trace  # show every time slice
./build/scheduler --jobs jobs.csv --aging 0        # your own jobs, no aging
```

| Option | Meaning | Default |
| --- | --- | --- |
| `--jobs FILE` | CSV job file; `-` reads stdin | demo workload |
| `--policy NAME` | `fcfs`, `rr` or `priority` | `priority` |
| `--workers N` | number of worker threads | 4 |
| `--quantum MS` | time slice for `rr` and `priority` | 10 |
| `--aging MS` | waiting time per priority boost; 0 = off | 50 |
| `--trace` | print every time slice | |
| `--csv` | print only the summary, as CSV | |

### Job files

Times are in milliseconds. Priority 0 is the highest. Arrival is optional.

```csv
pid,priority,burst,arrival
1,5,100,0
2,1,60,20
```

`scripts/submit_job.py` creates job files or adds to them:

```sh
python3 scripts/submit_job.py jobs.csv add --priority 2 --burst 50
python3 scripts/submit_job.py jobs.csv random --count 30 --seed 1
```

### Benchmark

Compares every policy at several worker counts:

```sh
python3 scripts/benchmark.py --jobs jobs.csv --workers 1 2 4 8
```

### Docker

```sh
docker build -t os-scheduler .
docker run --rm os-scheduler --policy rr
docker run --rm -i os-scheduler --jobs - < jobs.csv
```

## Repo structure

- `src/`: `scheduler` (ready queue and policies), `worker` (thread pool),
  `simulation` (arrivals and metrics), `workload` (job files), `main` (CLI)
- `tests/`: unit and end-to-end tests
- `scripts/`: job generation and benchmarking
