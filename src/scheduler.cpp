#include "scheduler.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>

void validate(const Job& job) {
    const std::string name = "job " + std::to_string(job.pid) + ": ";
    if (job.pid <= 0) throw std::invalid_argument(name + "pid must be positive");
    if (job.priority < 0) throw std::invalid_argument(name + "priority must not be negative");
    if (job.burst <= 0) throw std::invalid_argument(name + "burst must be positive");
    if (job.arrival < 0) throw std::invalid_argument(name + "arrival must not be negative");
    if (job.io_every < 0 || job.io_wait < 0) {
        throw std::invalid_argument(name + "I/O times must not be negative");
    }
    if ((job.io_every == 0) != (job.io_wait == 0)) {
        throw std::invalid_argument(name + "io_every and io_wait must be set together");
    }
}

Scheduler::Scheduler(SchedulerConfig config, Clock clock, int workers)
    : config_(config), clock_(std::move(clock)) {
    if (config_.quantum <= 0) throw std::invalid_argument("quantum must be positive");
    if (config_.aging_interval < 0) throw std::invalid_argument("aging interval must not be negative");
    if (workers <= 0) throw std::invalid_argument("worker count must be positive");
    const int count = config_.queues == QueueMode::PerCore ? workers : 1;
    for (int i = 0; i < count; ++i) queues_.push_back(std::make_unique<RunQueue>(config_));
}

void Scheduler::submit(Job job) {
    validate(job);
    job.remaining = job.burst;
    job.until_io = job.io_every;
    {
        std::lock_guard<std::mutex> lock(idle_mutex_);
        if (closed_) throw std::logic_error("submit() called on a closed scheduler");
        ++unfinished_;
        job.last_worker = next_queue_;
        next_queue_ = (next_queue_ + 1) % static_cast<int>(queues_.size());
    }
    job.submit_time = clock_();
    const int worker = job.last_worker;
    push(std::move(job), RunQueue::Reason::New, worker);
}

std::optional<Job> Scheduler::get_next(int worker) {
    while (true) {
        if (auto job = take(worker)) return job;

        std::unique_lock<std::mutex> lock(idle_mutex_);
        // No ready jobs is not enough to stop: a job that is running or blocked
        // on I/O may still come back.
        const auto done = [this] { return closed_ && unfinished_ == 0; };
        ++sleepers_;
        idle_.wait(lock, [&] { return has_ready() || done(); });
        --sleepers_;
        if (done()) return std::nullopt;
        // Another worker may take the job first, in which case we loop.
    }
}

void Scheduler::charge(Job& job, double elapsed) const {
    job.cpu_time += elapsed;
    if (config_.policy == Policy::Fair) job.vruntime += elapsed / fair_weight(job.priority);
}

void Scheduler::requeue(Job job, int worker) {
    push(std::move(job), RunQueue::Reason::Expired, worker);
}

void Scheduler::wake(Job job) {
    const int worker = job.last_worker;
    push(std::move(job), RunQueue::Reason::Woken, worker);
}

void Scheduler::finish() {
    if (--unfinished_ == 0) {
        std::lock_guard<std::mutex> lock(idle_mutex_);
        idle_.notify_all();
    }
}

void Scheduler::close() {
    std::lock_guard<std::mutex> lock(idle_mutex_);
    closed_ = true;
    idle_.notify_all();
}

int Scheduler::time_slice(const Job& job) const {
    int slice = job.remaining;
    if (config_.policy != Policy::Fcfs) slice = std::min(slice, config_.quantum);
    if (job.io_every > 0) slice = std::min(slice, job.until_io);
    return slice;
}

// A worker going to sleep raises sleepers_ and then checks the queues. A push
// fills a queue and then checks sleepers_. These are sequentially consistent
// atomics, so at least one side sees the other and no wakeup is lost. The common
// case, with nobody asleep, touches no shared lock.
void Scheduler::push(Job job, RunQueue::Reason reason, int worker) {
    const std::size_t ready = queue_for(worker).push(std::move(job), reason, clock_());
    // The worker requeueing a job is about to ask for another. If this is the only
    // one, waking an idle worker would just move the job to a different core.
    if (reason == RunQueue::Reason::Expired && ready == 1) return;
    if (sleepers_ > 0) {
        std::lock_guard<std::mutex> lock(idle_mutex_);
        idle_.notify_one();
    }
}

std::optional<Job> Scheduler::take(int worker) {
    RunQueue& own = queue_for(worker);
    if (own.size() > 0) {
        if (auto job = own.pop(clock_())) return job;
    }
    for (std::size_t offset = 1; offset < queues_.size(); ++offset) {
        RunQueue& victim = queue_for(worker + static_cast<int>(offset));
        if (victim.size() == 0) continue;
        // Never hold two queue locks at once, so stealing cannot deadlock.
        if (auto job = victim.pop_for_migration(clock_())) {
            own.adopt(*job);
            ++steals_;
            return job;
        }
    }
    return std::nullopt;
}

bool Scheduler::has_ready() const {
    return std::any_of(queues_.begin(), queues_.end(),
                       [](const auto& queue) { return queue->size() > 0; });
}
