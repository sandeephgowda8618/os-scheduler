#pragma once

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "job.h"

enum class Policy {
    Fcfs,        // First come, first served; runs to completion.
    RoundRobin,  // FIFO queue with a fixed time slice.
    Priority,    // Best priority first, re-evaluated after every time slice.
};

std::string to_string(Policy policy);

struct SchedulerConfig {
    Policy policy = Policy::Priority;
    int quantum = 10;         // Time slice in ms (ignored by Fcfs).
    int aging_interval = 50;  // Priority improves by 1 per this many ms spent
                              // waiting. 0 disables aging.
};

// Throws std::invalid_argument if the job cannot be scheduled.
void validate(const Job& job);

// The ready queue shared by all worker threads. Every method is thread-safe.
//
// Life of a job: submit() -> get_next() -> requeue() or finish().
class Scheduler {
public:
    // Returns the current time in ms. Injected so tests can control it.
    using Clock = std::function<double()>;

    Scheduler(SchedulerConfig config, Clock clock);

    // Adds a new job. Throws std::logic_error after close().
    void submit(Job job);

    // Removes and returns the next job to run, blocking while the queue is
    // empty but more work may still appear. Returns nullopt once the scheduler
    // is closed and every submitted job has finished.
    std::optional<Job> get_next();

    // Hands back a job whose time slice expired before it completed.
    void requeue(Job job);

    // Reports that a job returned by get_next() has completed.
    void finish();

    // Declares that no more jobs will be submitted.
    void close();

    // How long the job may run before it must be requeued or finished.
    int time_slice(const Job& job) const;

private:
    struct Entry {
        Job job;
        double enqueued_at;
        std::uint64_t sequence;  // Breaks ties in FIFO order.
    };

    void push_locked(Job job);
    std::size_t pick_locked() const;
    double effective_priority(const Entry& entry, double now) const;

    const SchedulerConfig config_;
    const Clock clock_;

    std::mutex mutex_;
    std::condition_variable changed_;
    std::vector<Entry> ready_;
    std::uint64_t next_sequence_ = 0;
    std::size_t unfinished_ = 0;  // Submitted but not finished; includes running.
    bool closed_ = false;
};
