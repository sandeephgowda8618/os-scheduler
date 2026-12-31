# Multithreaded Linux Task Scheduler

A user-space simulation of an operating system's task scheduler, written in C++17.
Each worker thread acts as one CPU core. The workers share a ready queue and run
jobs in real time under a choice of scheduling policies.

![The same jobs under two schedulers](docs/timeline.gif)

*P1 and P2 are long batch jobs; P3 to P5 are interactive. First come, first served
makes them wait for the batch jobs. The fair scheduler responds almost at once.*

## Features

- **Multithreaded workers**: a pool of `std::thread`s sharing one ready queue,
  synchronized with a mutex and a condition variable
- **Policies**: first come first served, round robin, priority, and a fair
  scheduler modelled on Linux's CFS
- **Per-core queues with work stealing**, as an alternative to one shared queue
- **I/O**: jobs can block and wake up again
- **Real programs**: schedule actual processes using `SIGSTOP` and `SIGCONT`
- **Timeline viewer**: play back and compare runs in the browser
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
./build/scheduler --policy fair --queues percore   # fair, with work stealing
./build/scheduler --commands examples/programs.txt # schedule real programs
```

| Option | Meaning | Default |
| --- | --- | --- |
| `--jobs FILE` | CSV job file; `-` reads stdin | demo workload |
| `--commands FILE` | run real programs instead of simulated jobs | |
| `--policy NAME` | `fcfs`, `rr`, `priority` or `fair` | `priority` |
| `--queues MODE` | `shared`, or `percore` with work stealing | `shared` |
| `--workers N` | number of worker threads | 4 |
| `--quantum MS` | time slice, except for `fcfs` | 10 |
| `--aging MS` | `priority` only: waiting time per priority boost; 0 = off | 50 |
| `--trace` | print every time slice | |
| `--csv` | print only the summary, as CSV | |
| `--json` | print the full trace, for the timeline viewer | |

### Job files

Times are in milliseconds. Priority 0 is the highest. Arrival is optional, and so
are the I/O columns: job 2 below blocks for 30 ms after every 5 ms of CPU time.

```csv
pid,priority,burst,arrival,io_every,io_wait
1,5,100,0
2,1,60,20,5,30
```

`scripts/submit_job.py` creates job files or adds to them:

```sh
python3 scripts/submit_job.py jobs.csv add --priority 2 --burst 50
python3 scripts/submit_job.py jobs.csv random --count 30 --seed 1
```

### Real programs

A command file has one `priority,command` per line. Each command is started
paused, then resumed and paused again as the scheduler decides. Ctrl-C kills them all.

```
0,python3 train.py
5,make -C other-project
```

### Timeline viewer

Open `docs/index.html` in a browser. It comes with recorded runs; to see your own,
save a trace and choose **Open a trace**:

```sh
./build/scheduler --policy fair --json > trace.json
```

`scripts/make_traces.py` records the built-in runs again.

### Benchmarks

Compare every policy at several worker counts:

```sh
python3 scripts/benchmark.py --jobs jobs.csv --workers 1 2 4 8
```

`./build/bench_queues` compares the shared queue with per-core queues using 1 µs time
slices, so queue overhead dominates. On a 14-core Apple silicon Mac:

| Workers | Shared (M slices/s) | Per-core (M slices/s) | Speedup |
| ---: | ---: | ---: | ---: |
| 1 | 0.93 | 0.94 | 1.02x |
| 2 | 1.77 | 1.87 | 1.06x |
| 4 | 2.85 | 3.68 | 1.29x |
| 8 | 0.95 | 7.31 | 7.69x |

### Docker

```sh
docker build -t os-scheduler .
docker run --rm os-scheduler --policy rr
docker run --rm -i os-scheduler --jobs - < jobs.csv
```

## Repo structure

- `src/`: the scheduler; [design.md](design.md) describes each part
- `docs/`: timeline viewer
- `examples/`: job and command files
- `bench/`: queue benchmark
- `tests/`: unit and end-to-end tests
- `scripts/`: job generation and benchmarking
