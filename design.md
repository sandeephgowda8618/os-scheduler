# Design

## Overview

```
main thread                 Scheduler                  WorkerPool
submits jobs   --submit-->  RunQueue(s)  --get_next--> N threads --> Executor
as they arrive                  ^        <--requeue--      |         runs one slice
                                |        <--finish---      |
                                +--wake-- IoDevice <-block-+
```

- **Job** (`job.h`) is a simplified process control block: pid, priority, burst,
  arrival, remaining time and timestamps.
- **RunQueue** holds ready jobs and applies the policy.
- **Scheduler** hands jobs to workers from one queue or several. It creates no
  threads and takes its clock as a parameter, so tests can control time.
- **WorkerPool** runs the threads. Each takes a job, runs one slice, then requeues
  it, finishes it, or passes it to the IoDevice.
- **Executor** defines what running means: `SimulatedExecutor` sleeps,
  `ProcessExecutor` resumes and pauses a real process.
- **IoDevice** holds blocked jobs and wakes each one when its wait is over.
- **run_jobs()** connects them, submits jobs at their arrival times and computes
  the metrics.

## Policies

| Policy | Picks | Time slice |
| --- | --- | --- |
| `fcfs` | front of the queue | until done or blocked |
| `rr` | front of the queue | quantum |
| `priority` | lowest effective priority value, FIFO on ties | quantum |
| `fair` | lowest virtual runtime, FIFO on ties | quantum |

A job that uses up its slice goes to the back of the queue. Under `priority`, this
means an urgent arrival waits at most one quantum for a running, less urgent job.

### Aging

    effective priority = max(0, priority - floor(time waiting / aging interval))

Waiting time counts from when the job last entered the queue, so running resets
the boost. A waiting job eventually reaches 0, the highest priority. Ties are FIFO,
so jobs that arrive later cannot overtake it. This prevents starvation.

Because effective priorities change as time passes, a heap would go stale. The
queue is a vector that is scanned on each pick: O(n), which is fine at this scale.

### Fair

Based on Linux's Completely Fair Scheduler. Each job has a virtual runtime: its CPU
time divided by its weight. The job with the least runs next, so over time jobs get
CPU in proportion to their weights. Each priority step is worth a factor of 1.25, as
with Linux nice levels.

- A new job starts at the queue's minimum virtual runtime. Starting at zero would let
  it monopolize the CPU until it caught up.
- A job waking from I/O starts at most one quantum behind that minimum. It responds
  quickly but cannot save up the time it slept.

Real CFS keeps jobs in a red-black tree and varies the slice length with load. This
version scans a list and uses a fixed quantum. Linux replaced CFS with EEVDF in 6.6.

## Shared and per-core queues

With one shared queue, every worker needs the same lock for every slice. With
`--queues percore`, each worker has its own queue and lock. New jobs are dealt out in
turn, and jobs return to the core they last ran on. A worker whose queue is empty
steals from the others.

The price is that policies apply per core. An urgent job can wait on a busy core while
another core runs something less urgent, because only idle workers steal. Linux also
rebalances periodically; this project does not.

Virtual runtimes only compare within one queue, so a stolen job carries its offset from
the old queue's minimum over to the new one.

## Real programs

Each command runs under `/bin/sh` in its own process group, so signals reach everything
it starts. It pauses itself before running the command. A slice is `SIGCONT`, a wait,
then `SIGSTOP`; the worker confirms that the process has stopped before moving on.

## Concurrency

- Each queue has its own mutex. No lock is held while a job runs, and no thread holds
  two queue locks at once, so stealing cannot deadlock.
- Pushing a job takes the idle lock only if a worker is asleep. The worker announces
  that it is going to sleep and then checks the queues; the pusher adds the job and then
  checks for sleepers. At least one sees the other, so no wakeup is lost.
- Idle workers sleep on a condition variable rather than polling.
- A job is held either by the queue or by exactly one worker, so it can never run
  on two workers at once.
- A worker that requeues its only job does not wake anyone, since it is about to take
  that job back. Otherwise idle cores would keep stealing it.
- Empty queues do not mean the work is done, since a running or blocked job may
  come back. Workers exit only once the scheduler is closed **and** the count of
  unfinished jobs is zero.
- Each worker records results in its own buffer, which is read after the threads
  are joined, so recording needs no lock.

## Metrics

- **Response**: submission to first run
- **Turnaround**: submission to completion
- **Waiting**: turnaround minus time on a CPU and time blocked on I/O
- **Utilization**: busy worker time / (workers x makespan)

## Limitations

- For simulated jobs, workers sleep to simulate CPU work. Nothing is computed, so any number of
  simulated cores can run on any machine.
- Runs are in real time. The OS usually wakes a sleeping thread slightly late, so
  slices run a little over and results vary between runs. Compare policies by
  trend, not by single milliseconds.
- Preemption happens only at the end of a slice.
- I/O requests never queue behind each other.
- A real program that is waiting for I/O still occupies its worker, because the
  scheduler cannot see inside it.
- Workers limit how many real programs run at once, but the OS still picks the
  physical cores.
- Killing the scheduler with `SIGKILL` leaves real programs paused.
