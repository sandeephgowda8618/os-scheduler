#include "io_device.h"

#include <chrono>
#include <utility>

IoDevice::IoDevice(Scheduler& scheduler, Scheduler::Clock clock)
    : scheduler_(scheduler), clock_(std::move(clock)), thread_(&IoDevice::run, this) {}

IoDevice::~IoDevice() { stop(); }

std::vector<IoWait> IoDevice::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    changed_.notify_one();
    if (thread_.joinable()) thread_.join();
    return std::move(waits_);
}

void IoDevice::block(Job job) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const double now = clock_();
        const double due = now + job.io_wait;
        pending_.emplace(due, Pending{std::move(job), now});
    }
    changed_.notify_one();
}

void IoDevice::run() {
    std::unique_lock<std::mutex> lock(mutex_);
    while (!stopping_) {
        if (pending_.empty()) {
            changed_.wait(lock);
            continue;
        }
        const double now = clock_();
        const auto first = pending_.begin();
        if (first->first > now) {
            changed_.wait_for(lock, std::chrono::duration<double, std::milli>(first->first - now));
            continue;
        }
        Pending done = std::move(first->second);
        pending_.erase(first);
        waits_.push_back({done.job.pid, done.start, now});
        done.job.io_time += now - done.start;
        lock.unlock();
        scheduler_.wake(std::move(done.job));
        lock.lock();
    }
}
