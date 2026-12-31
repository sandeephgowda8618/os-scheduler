#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

#include "job.h"
#include "run_queue.h"

// Throws std::invalid_argument if the job cannot be scheduled.
void validate(const Job& job);

// Hands ready jobs to workers. Every method is thread-safe.
//
// Life of a job:
//   submit() -> get_next() -> requeue(), or finish(), or block for I/O -> wake()
class Scheduler {
public:
    // Returns the current time in ms. Injected so tests can control it.
    using Clock = std::function<double()>;

    Scheduler(SchedulerConfig config, Clock clock, int workers = 1);

    // Adds a new job. Throws std::logic_error after close().
    void submit(Job job);

    // Removes and returns the next job for this worker, blocking while nothing
    // is ready but more work may still appear. Returns nullopt once the
    // scheduler is closed and every submitted job has finished.
    std::optional<Job> get_next(int worker = 0);

    // Adds CPU time to the job's accounts.
    void charge(Job& job, double elapsed) const;

    // Hands back a job whose time slice expired before it completed. The worker
    // must call get_next() afterwards: if this is the only ready job, no other
    // worker is woken for it.
    void requeue(Job job, int worker = 0);

    // Hands back a job whose I/O has completed.
    void wake(Job job);

    // Reports that a job returned by get_next() has completed.
    void finish();

    // Declares that no more jobs will be submitted.
    void close();

    // How long the job may run before it must give up the CPU.
    int time_slice(const Job& job) const;

    // How many jobs idle workers have taken from other workers' queues.
    std::size_t steals() const { return steals_.load(); }

private:
    RunQueue& queue_for(int worker) { return *queues_[static_cast<std::size_t>(worker) % queues_.size()]; }
    void push(Job job, RunQueue::Reason reason, int worker);
    std::optional<Job> take(int worker);
    bool has_ready() const;

    const SchedulerConfig config_;
    const Clock clock_;
    std::vector<std::unique_ptr<RunQueue>> queues_;

    std::mutex idle_mutex_;  // Guards sleeping, closing and submitting.
    std::condition_variable idle_;
    bool closed_ = false;
    int next_queue_ = 0;
    std::atomic<int> sleepers_{0};
    std::atomic<std::size_t> unfinished_{0};  // Submitted but not finished.
    std::atomic<std::size_t> steals_{0};
};
