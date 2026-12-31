# Design

## Overview

```
main thread                 Scheduler                  WorkerPool
submits jobs   --submit-->  ready queue  --get_next--> N threads
as they arrive              (one mutex)  <--requeue--  run one slice at a time
                                         <--finish---
```

- **Job** (`job.h`) is a simplified process control block: pid, priority, burst,
  arrival, remaining time and timestamps.
- **Scheduler** decides which job runs next and for how long. It creates no
  threads and takes its clock as a parameter, so tests can control time.
- **WorkerPool** runs the threads. Each takes a job, runs one slice, then requeues
  or finishes it.
- **simulate()** connects them, submits jobs at their arrival times and computes
  the metrics.

## Policies

| Policy | Picks | Time slice |
| --- | --- | --- |
| `fcfs` | front of the queue | whole burst |
| `rr` | front of the queue | quantum |
| `priority` | lowest effective priority value, FIFO on ties | quantum |

A job that uses up its slice goes to the back of the queue. Under `priority`, this
means an urgent arrival waits at most one quantum for a running, less urgent job.

### Aging

    effective priority = max(0, priority - floor(time waiting / aging interval))

Waiting time counts from when the job last entered the queue, so running resets
the boost. A waiting job eventually reaches 0, the highest priority. Ties are FIFO,
so jobs that arrive later cannot overtake it. This prevents starvation.

Because effective priorities change as time passes, a heap would go stale. The
queue is a vector that is scanned on each pick: O(n), which is fine at this scale.

## Concurrency

- One mutex guards the ready queue, and it is never held while a job runs.
- Idle workers sleep on a condition variable rather than polling.
- A job is held either by the queue or by exactly one worker, so it can never run
  on two workers at once.
- An empty queue does not mean the work is done, since a running job may be
  requeued. Workers exit only once the scheduler is closed **and** the count of
  unfinished jobs is zero.
- Each worker records results in its own buffer, which is read after the threads
  are joined, so recording needs no lock.

## Metrics

- **Response**: submission to first run
- **Turnaround**: submission to completion
- **Waiting**: turnaround minus time on a CPU
- **Utilization**: busy worker time / (workers x makespan)

## Limitations

- Workers sleep to simulate CPU work. Nothing is computed, so any number of
  simulated cores can run on any machine.
- Runs are in real time. The OS usually wakes a sleeping thread slightly late, so
  slices run a little over and results vary between runs. Compare policies by
  trend, not by single milliseconds.
- Preemption happens only at the end of a slice.
- Jobs are CPU-only: there is no I/O, blocking, or CPU affinity.
