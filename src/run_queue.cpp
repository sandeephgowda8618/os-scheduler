#include "run_queue.h"

#include <algorithm>
#include <cmath>
#include <utility>

std::string to_string(Policy policy) {
    switch (policy) {
        case Policy::Fcfs: return "fcfs";
        case Policy::RoundRobin: return "rr";
        case Policy::Priority: return "priority";
        case Policy::Fair: return "fair";
    }
    return "unknown";
}

std::string to_string(QueueMode mode) {
    return mode == QueueMode::Shared ? "shared" : "percore";
}

double fair_weight(int priority) { return std::pow(1.25, -std::min(priority, 39)); }

std::size_t RunQueue::push(Job job, Reason reason, double now) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (reason == Reason::New) {
        // Starting at zero would let a new job monopolize the CPU until it had
        // caught up with jobs that have been running for a long time.
        job.vruntime = min_vruntime_;
    } else if (reason == Reason::Woken) {
        // A job that slept gets a small head start, so interactive jobs respond
        // quickly, but it cannot bank all the time it was away.
        job.vruntime = std::max(job.vruntime, min_vruntime_ - config_.quantum);
    }
    entries_.push_back({std::move(job), now});
    size_.store(entries_.size());
    return entries_.size();
}

std::optional<Job> RunQueue::pop(double now) {
    std::lock_guard<std::mutex> lock(mutex_);
    return pop_locked(now);
}

std::optional<Job> RunQueue::pop_for_migration(double now) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto job = pop_locked(now);
    if (job) job->vruntime -= min_vruntime_;
    return job;
}

void RunQueue::adopt(Job& job) {
    std::lock_guard<std::mutex> lock(mutex_);
    job.vruntime += min_vruntime_;
}

std::optional<Job> RunQueue::pop_locked(double now) {
    if (entries_.empty()) return std::nullopt;
    const auto chosen = entries_.begin() + static_cast<std::ptrdiff_t>(pick_locked(now));
    Job job = std::move(chosen->job);
    entries_.erase(chosen);
    size_.store(entries_.size());
    min_vruntime_ = std::max(min_vruntime_, job.vruntime);
    return job;
}

// Aging changes priorities while jobs wait, which would invalidate a heap, so
// the ranked policies scan. Ties go to the job that has been queued longest.
std::size_t RunQueue::pick_locked(double now) const {
    if (config_.policy == Policy::Fcfs || config_.policy == Policy::RoundRobin) return 0;

    std::size_t best = 0;
    double best_rank = rank(entries_[0], now);
    for (std::size_t i = 1; i < entries_.size(); ++i) {
        const double candidate = rank(entries_[i], now);
        if (candidate < best_rank) {
            best = i;
            best_rank = candidate;
        }
    }
    return best;
}

double RunQueue::rank(const Entry& entry, double now) const {
    if (config_.policy == Policy::Fair) return entry.job.vruntime;
    if (config_.aging_interval == 0) return entry.job.priority;
    const double boost = std::floor((now - entry.enqueued_at) / config_.aging_interval);
    // Clamping at 0 lets a starved job tie with the top priority, where FIFO
    // order guarantees that it runs before anything that arrives later.
    return std::max(0.0, entry.job.priority - boost);
}
