#pragma once

#include <thread>
#include <vector>

#include "executor.h"
#include "io_device.h"
#include "job.h"
#include "scheduler.h"

// One uninterrupted run of a job on a worker.
struct Slice {
    int worker;
    int pid;
    double start;
    double end;
};

// A group of threads, each acting as one CPU core.
class WorkerPool {
public:
    WorkerPool(int count, Scheduler& scheduler, Executor& executor, IoDevice& io,
               Scheduler::Clock clock);

    // Closes the scheduler and waits for the remaining jobs.
    ~WorkerPool();

    WorkerPool(const WorkerPool&) = delete;
    WorkerPool& operator=(const WorkerPool&) = delete;

    // Blocks until the scheduler is closed and drained.
    void join();

    // Only valid after join().
    std::vector<Job> finished_jobs() const;
    std::vector<Slice> slices() const;

private:
    // Each thread writes only to its own output, so no locking is needed.
    struct Output {
        std::vector<Job> finished;
        std::vector<Slice> slices;
    };

    void run(int id);

    Scheduler& scheduler_;
    Executor& executor_;
    IoDevice& io_;
    const Scheduler::Clock clock_;
    std::vector<Output> outputs_;
    std::vector<std::thread> threads_;
};
