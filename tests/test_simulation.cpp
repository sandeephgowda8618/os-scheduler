// End-to-end tests on real threads. Assertions rely on lower time bounds and
// ordering, never on upper bounds, so a slow machine cannot make them fail.
#include <gtest/gtest.h>

#include <map>
#include <set>
#include <stdexcept>
#include <vector>

#include "simulation.h"

namespace {

Job make_job(int pid, int priority, int burst, int arrival = 0) {
    Job job;
    job.pid = pid;
    job.priority = priority;
    job.burst = burst;
    job.arrival = arrival;
    return job;
}

bool any_overlap(const std::vector<Slice>& slices) {
    for (std::size_t i = 1; i < slices.size(); ++i) {
        for (std::size_t j = 0; j < i; ++j) {
            if (slices[i].start < slices[j].end && slices[j].start < slices[i].end) return true;
        }
    }
    return false;
}

TEST(Simulation, EveryJobRunsToCompletionExactlyOnce) {
    for (Policy policy : {Policy::Fcfs, Policy::RoundRobin, Policy::Priority}) {
        std::vector<Job> jobs;
        for (int pid = 1; pid <= 100; ++pid) jobs.push_back(make_job(pid, pid % 7, 1 + pid % 5));
        const auto result = simulate(jobs, {policy, 2, 10}, 8);

        ASSERT_EQ(result.jobs.size(), jobs.size());
        for (std::size_t i = 0; i < jobs.size(); ++i) {
            const Job& job = result.jobs[i];
            EXPECT_EQ(job.pid, jobs[i].pid);
            EXPECT_EQ(job.remaining, 0);
            EXPECT_EQ(job.slices, policy == Policy::Fcfs ? 1 : (job.burst + 1) / 2);
            EXPECT_GE(job.cpu_time, job.burst);
            EXPECT_GE(job.waiting(), -1e-6);
        }
    }
}

TEST(Simulation, WorkersRunInParallelButNeverShareAJob) {
    std::vector<Job> jobs;
    for (int pid = 1; pid <= 8; ++pid) jobs.push_back(make_job(pid, 0, 60));
    const auto result = simulate(jobs, {Policy::RoundRobin, 20, 0}, 4);

    EXPECT_TRUE(any_overlap(result.slices));
    std::set<int> workers;
    std::map<int, std::vector<Slice>> by_pid;
    for (const auto& slice : result.slices) {
        workers.insert(slice.worker);
        by_pid[slice.pid].push_back(slice);
    }
    EXPECT_GT(workers.size(), 1u);
    for (const auto& [pid, slices] : by_pid) EXPECT_FALSE(any_overlap(slices)) << "pid " << pid;
}

TEST(Simulation, SingleWorkerNeverOverlaps) {
    const auto result = simulate({make_job(1, 0, 20), make_job(2, 0, 20)}, {Policy::RoundRobin, 5, 0}, 1);
    EXPECT_FALSE(any_overlap(result.slices));
}

TEST(Simulation, UrgentArrivalPreemptsAtTheNextSlice) {
    const auto result =
        simulate({make_job(1, 5, 200), make_job(2, 0, 10, 30)}, {Policy::Priority, 10, 0}, 1);
    EXPECT_LT(result.jobs[1].finish_time, result.jobs[0].finish_time);
}

TEST(Simulation, JobsAreNotStartedBeforeTheyArrive) {
    const auto result = simulate({make_job(1, 0, 5, 40), make_job(2, 0, 5)}, {}, 2);
    EXPECT_GE(result.jobs[0].start_time, 40);
}

TEST(Simulation, HandlesNoJobs) {
    EXPECT_TRUE(simulate({}, {}, 4).jobs.empty());
}

TEST(Simulation, RejectsInvalidInput) {
    EXPECT_THROW(simulate({make_job(1, 0, 5), make_job(1, 0, 5)}, {}, 1), std::invalid_argument);
    EXPECT_THROW(simulate({make_job(1, 0, 0)}, {}, 1), std::invalid_argument);
    EXPECT_THROW(simulate({make_job(1, 0, 5)}, {}, 0), std::invalid_argument);
}

TEST(Metrics, MatchHandComputedValues) {
    Job a = make_job(1, 0, 30);
    a.submit_time = 0, a.start_time = 0, a.finish_time = 50, a.cpu_time = 30;
    Job b = make_job(2, 0, 50);
    b.submit_time = 10, b.start_time = 20, b.finish_time = 100, b.cpu_time = 50;

    const Metrics m = compute_metrics({a, b}, 2);
    EXPECT_DOUBLE_EQ(m.makespan, 100);
    EXPECT_DOUBLE_EQ(m.throughput, 20);
    EXPECT_DOUBLE_EQ(m.utilization, 0.4);
    EXPECT_DOUBLE_EQ(m.avg_turnaround, 70);
    EXPECT_DOUBLE_EQ(m.avg_waiting, 30);
    EXPECT_DOUBLE_EQ(m.avg_response, 5);
}

}  // namespace
