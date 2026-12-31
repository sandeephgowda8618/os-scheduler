#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string>

#include "job.h"

enum class Policy {
    Fcfs,        // First come, first served; runs until done or blocked.
    RoundRobin,  // FIFO queue with a fixed time slice.
    Priority,    // Best priority first, re-evaluated after every time slice.
    Fair,        // Least weighted CPU time first, like Linux's CFS.
};

enum class QueueMode {
    Shared,   // One queue for all workers.
    PerCore,  // One queue per worker; idle workers steal.
};

std::string to_string(Policy policy);
std::string to_string(QueueMode mode);

struct SchedulerConfig {
    Policy policy = Policy::Priority;
    int quantum = 10;         // Time slice in ms (ignored by Fcfs).
    int aging_interval = 50;  // Priority policy: priority improves by 1 per this
                              // many ms spent waiting. 0 disables aging.
    QueueMode queues = QueueMode::Shared;
};

// CPU share of a job under the Fair policy, relative to priority 0. As with
// Linux nice levels, each step is worth a factor of 1.25 and there are 40.
double fair_weight(int priority);

// A thread-safe queue of ready jobs, ordered by the scheduling policy.
class alignas(128) RunQueue {  // Aligned so queues do not share cache lines.
public:
    enum class Reason { New, Expired, Woken };

    explicit RunQueue(const SchedulerConfig& config) : config_(config) {}

    // Returns the new size of the queue.
    std::size_t push(Job job, Reason reason, double now);
    std::optional<Job> pop(double now);

    // Like pop(), but for a job moving to another queue. Virtual runtimes only
    // compare within one queue, so the job leaves with its lead over this
    // queue, and adopt() turns that back into a virtual runtime.
    std::optional<Job> pop_for_migration(double now);
    void adopt(Job& job);

    std::size_t size() const { return size_.load(); }

private:
    struct Entry {
        Job job;
        double enqueued_at;
    };

    std::optional<Job> pop_locked(double now);
    std::size_t pick_locked(double now) const;
    double rank(const Entry& entry, double now) const;

    const SchedulerConfig config_;
    std::mutex mutex_;
    std::deque<Entry> entries_;  // In arrival order.
    double min_vruntime_ = 0;    // Never decreases.
    std::atomic<std::size_t> size_{0};
};
