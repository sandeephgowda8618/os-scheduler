#include "scheduler.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

std::string to_string(Policy policy) {
    switch (policy) {
        case Policy::Fcfs: return "fcfs";
        case Policy::RoundRobin: return "rr";
        case Policy::Priority: return "priority";
    }
    return "unknown";
}

void validate(const Job& job) {
    const std::string name = "job " + std::to_string(job.pid) + ": ";
    if (job.pid <= 0) throw std::invalid_argument(name + "pid must be positive");
    if (job.priority < 0) throw std::invalid_argument(name + "priority must not be negative");
    if (job.burst <= 0) throw std::invalid_argument(name + "burst must be positive");
    if (job.arrival < 0) throw std::invalid_argument(name + "arrival must not be negative");
}

Scheduler::Scheduler(SchedulerConfig config, Clock clock)
    : config_(config), clock_(std::move(clock)) {
    if (config_.quantum <= 0) throw std::invalid_argument("quantum must be positive");
    if (config_.aging_interval < 0) throw std::invalid_argument("aging interval must not be negative");
}

void Scheduler::submit(Job job) {
    validate(job);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (closed_) throw std::logic_error("submit() called on a closed scheduler");
        job.remaining = job.burst;
        job.submit_time = clock_();
        push_locked(std::move(job));
        ++unfinished_;
    }
    changed_.notify_one();
}

std::optional<Job> Scheduler::get_next() {
    std::unique_lock<std::mutex> lock(mutex_);
    // An empty queue is not enough to stop: a job running on another worker
    // may still be requeued.
    changed_.wait(lock, [this] {
        return !ready_.empty() || (closed_ && unfinished_ == 0);
    });
    if (ready_.empty()) return std::nullopt;

    const auto chosen = ready_.begin() + static_cast<std::ptrdiff_t>(pick_locked());
    Job job = std::move(chosen->job);
    ready_.erase(chosen);
    return job;
}

void Scheduler::requeue(Job job) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        push_locked(std::move(job));
    }
    changed_.notify_one();
}

void Scheduler::finish() {
    bool all_done;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        --unfinished_;
        all_done = closed_ && unfinished_ == 0;
    }
    if (all_done) changed_.notify_all();
}

void Scheduler::close() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        closed_ = true;
    }
    changed_.notify_all();
}

int Scheduler::time_slice(const Job& job) const {
    if (config_.policy == Policy::Fcfs) return job.remaining;
    return std::min(config_.quantum, job.remaining);
}

void Scheduler::push_locked(Job job) {
    ready_.push_back({std::move(job), clock_(), next_sequence_++});
}

// ready_ is always in sequence order, so FIFO policies take the front. Aging
// changes priorities while jobs wait, which would invalidate a heap, so
// priority scheduling scans the queue instead.
std::size_t Scheduler::pick_locked() const {
    if (config_.policy != Policy::Priority) return 0;

    const double now = clock_();
    std::size_t best = 0;
    for (std::size_t i = 1; i < ready_.size(); ++i) {
        if (effective_priority(ready_[i], now) < effective_priority(ready_[best], now)) best = i;
    }
    return best;
}

double Scheduler::effective_priority(const Entry& entry, double now) const {
    if (config_.aging_interval == 0) return entry.job.priority;
    const double boost = std::floor((now - entry.enqueued_at) / config_.aging_interval);
    // Clamping at 0 lets a starved job tie with the top priority, where FIFO
    // order guarantees that it runs before anything that arrives later.
    return std::max(0.0, entry.job.priority - boost);
}
