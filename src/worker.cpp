#include "worker.h"

#include <stdexcept>
#include <utility>

WorkerPool::WorkerPool(int count, Scheduler& scheduler, Executor& executor, IoDevice& io,
                       Scheduler::Clock clock)
    : scheduler_(scheduler), executor_(executor), io_(io), clock_(std::move(clock)) {
    if (count <= 0) throw std::invalid_argument("worker count must be positive");
    outputs_.resize(static_cast<std::size_t>(count));
    threads_.reserve(outputs_.size());
    try {
        for (int id = 0; id < count; ++id) threads_.emplace_back(&WorkerPool::run, this, id);
    } catch (...) {
        // The destructor does not run if the constructor throws.
        scheduler_.close();
        join();
        throw;
    }
}

WorkerPool::~WorkerPool() {
    scheduler_.close();
    join();
}

void WorkerPool::join() {
    for (auto& thread : threads_) {
        if (thread.joinable()) thread.join();
    }
}

void WorkerPool::run(int id) {
    Output& output = outputs_[static_cast<std::size_t>(id)];

    while (auto next = scheduler_.get_next(id)) {
        Job job = std::move(*next);
        job.last_worker = id;

        const double start = clock_();
        if (job.slices == 0) job.start_time = start;
        const Outcome outcome = executor_.run(job, scheduler_.time_slice(job));
        const double end = clock_();

        scheduler_.charge(job, end - start);
        ++job.slices;
        output.slices.push_back({id, job.pid, start, end});

        switch (outcome) {
            case Outcome::Expired:
                scheduler_.requeue(std::move(job), id);
                break;
            case Outcome::Blocked:
                io_.block(std::move(job));
                break;
            case Outcome::Finished:
                job.finish_time = end;
                output.finished.push_back(std::move(job));
                scheduler_.finish();
                break;
        }
    }
}

std::vector<Job> WorkerPool::finished_jobs() const {
    std::vector<Job> all;
    for (const auto& output : outputs_) {
        all.insert(all.end(), output.finished.begin(), output.finished.end());
    }
    return all;
}

std::vector<Slice> WorkerPool::slices() const {
    std::vector<Slice> all;
    for (const auto& output : outputs_) {
        all.insert(all.end(), output.slices.begin(), output.slices.end());
    }
    return all;
}
