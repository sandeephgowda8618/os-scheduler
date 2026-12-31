#pragma once

#include <condition_variable>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

#include "job.h"
#include "scheduler.h"

struct IoWait {
    int pid;
    double start;
    double end;
};

// Holds jobs that are blocked on I/O and wakes each one when its request
// completes. Requests do not queue behind each other.
class IoDevice {
public:
    IoDevice(Scheduler& scheduler, Scheduler::Clock clock);
    ~IoDevice();

    IoDevice(const IoDevice&) = delete;
    IoDevice& operator=(const IoDevice&) = delete;

    void block(Job job);

    // Only call once every job has finished.
    std::vector<IoWait> stop();

private:
    struct Pending {
        Job job;
        double start;
    };

    void run();

    Scheduler& scheduler_;
    const Scheduler::Clock clock_;
    std::mutex mutex_;
    std::condition_variable changed_;
    std::multimap<double, Pending> pending_;  // Keyed by completion time.
    std::vector<IoWait> waits_;
    bool stopping_ = false;
    std::thread thread_;  // Last, so it starts after everything it uses.
};
