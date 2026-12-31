#pragma once

#include <vector>

#include "executor.h"
#include "io_device.h"
#include "job.h"
#include "scheduler.h"
#include "worker.h"

struct Metrics {
    double makespan = 0;     // First submission to last completion, in ms.
    double throughput = 0;   // Jobs per second.
    double utilization = 0;  // Fraction of worker time spent running jobs.
    double avg_waiting = 0;
    double avg_turnaround = 0;
    double avg_response = 0;
};

struct SimulationResult {
    std::vector<Job> jobs;      // Sorted by pid.
    std::vector<Slice> slices;  // Sorted by start time.
    std::vector<IoWait> io_waits;  // Sorted by end time.
    std::size_t steals = 0;
    Metrics metrics;
};

Metrics compute_metrics(const std::vector<Job>& jobs, int workers);

// Runs the jobs on `workers` threads in real time and blocks until all finish.
SimulationResult run_jobs(std::vector<Job> jobs, const SchedulerConfig& config, int workers,
                          Executor& executor);

// run_jobs() with simulated CPU work.
SimulationResult simulate(std::vector<Job> jobs, const SchedulerConfig& config, int workers);
