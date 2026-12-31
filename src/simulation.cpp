#include "simulation.h"

#include <algorithm>
#include <chrono>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

Metrics compute_metrics(const std::vector<Job>& jobs, int workers) {
    Metrics m;
    if (jobs.empty()) return m;

    double first_submit = jobs.front().submit_time;
    double last_finish = jobs.front().finish_time;
    double busy = 0;
    for (const auto& job : jobs) {
        first_submit = std::min(first_submit, job.submit_time);
        last_finish = std::max(last_finish, job.finish_time);
        busy += job.cpu_time;
        m.avg_waiting += job.waiting();
        m.avg_turnaround += job.turnaround();
        m.avg_response += job.response();
    }

    const auto count = static_cast<double>(jobs.size());
    m.avg_waiting /= count;
    m.avg_turnaround /= count;
    m.avg_response /= count;
    m.makespan = last_finish - first_submit;
    if (m.makespan > 0) {
        m.throughput = count / (m.makespan / 1000.0);
        m.utilization = busy / (m.makespan * workers);
    }
    return m;
}

SimulationResult run_jobs(std::vector<Job> jobs, const SchedulerConfig& config, int workers,
                          Executor& executor) {
    // Reject bad input before any thread starts.
    std::set<int> pids;
    for (const auto& job : jobs) {
        validate(job);
        if (!pids.insert(job.pid).second) {
            throw std::invalid_argument("duplicate pid " + std::to_string(job.pid));
        }
    }
    std::stable_sort(jobs.begin(), jobs.end(),
                     [](const Job& a, const Job& b) { return a.arrival < b.arrival; });

    const auto epoch = std::chrono::steady_clock::now();
    const auto clock = [epoch] {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - epoch).count();
    };

    Scheduler scheduler(config, clock, workers);
    IoDevice io(scheduler, clock);
    WorkerPool pool(workers, scheduler, executor, io, clock);

    // This thread plays the outside world, submitting jobs as they arrive.
    for (const auto& job : jobs) {
        std::this_thread::sleep_until(epoch + std::chrono::milliseconds(job.arrival));
        scheduler.submit(job);
    }
    scheduler.close();
    pool.join();

    SimulationResult result;
    result.jobs = pool.finished_jobs();
    result.slices = pool.slices();
    result.io_waits = io.stop();
    result.steals = scheduler.steals();
    std::sort(result.jobs.begin(), result.jobs.end(),
              [](const Job& a, const Job& b) { return a.pid < b.pid; });
    std::sort(result.slices.begin(), result.slices.end(),
              [](const Slice& a, const Slice& b) { return a.start < b.start; });
    result.metrics = compute_metrics(result.jobs, workers);
    return result;
}

SimulationResult simulate(std::vector<Job> jobs, const SchedulerConfig& config, int workers) {
    SimulatedExecutor executor;
    return run_jobs(std::move(jobs), config, workers, executor);
}
