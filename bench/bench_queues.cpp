// Compares one shared queue with per-core queues when time slices are tiny, so
// that the cost of getting the next job dominates. Prints CSV.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <functional>
#include <thread>
#include <utility>
#include <vector>

#include "scheduler.h"

namespace {

constexpr int kJobsPerWorker = 8;
constexpr int kSlicesPerJob = 5000;
constexpr int kRepeats = 5;
constexpr std::chrono::nanoseconds kWork{1000};

using SteadyClock = std::chrono::steady_clock;

double now_ms() {
    return std::chrono::duration<double, std::milli>(SteadyClock::now().time_since_epoch()).count();
}

void work(Scheduler& scheduler, int id) {
    while (auto job = scheduler.get_next(id)) {
        const auto end = SteadyClock::now() + kWork;
        while (SteadyClock::now() < end) {
        }
        if (--job->remaining == 0) scheduler.finish();
        else scheduler.requeue(std::move(*job), id);
    }
}

// Returns millions of slices per second.
double measure(QueueMode mode, int workers) {
    Scheduler scheduler({Policy::RoundRobin, 1, 0, mode}, now_ms, workers);
    const int jobs = workers * kJobsPerWorker;
    for (int pid = 1; pid <= jobs; ++pid) {
        Job job;
        job.pid = pid;
        job.burst = kSlicesPerJob;
        scheduler.submit(job);
    }
    scheduler.close();

    const double start = now_ms();
    std::vector<std::thread> threads;
    for (int id = 0; id < workers; ++id) threads.emplace_back(work, std::ref(scheduler), id);
    for (auto& thread : threads) thread.join();
    return jobs * static_cast<double>(kSlicesPerJob) / (now_ms() - start) / 1000;
}

double median(QueueMode mode, int workers) {
    std::vector<double> runs;
    for (int i = 0; i < kRepeats; ++i) runs.push_back(measure(mode, workers));
    std::sort(runs.begin(), runs.end());
    return runs[kRepeats / 2];
}

}  // namespace

int main() {
    const int cores = std::max(1, static_cast<int>(std::thread::hardware_concurrency()));
    std::printf("workers,shared_mslices_per_s,percore_mslices_per_s,speedup\n");
    for (int workers = 1; workers <= cores; workers *= 2) {
        const double shared = median(QueueMode::Shared, workers);
        const double percore = median(QueueMode::PerCore, workers);
        std::printf("%d,%.2f,%.2f,%.2f\n", workers, shared, percore, percore / shared);
        std::fflush(stdout);
    }
}
