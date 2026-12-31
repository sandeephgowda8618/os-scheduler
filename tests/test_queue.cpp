// Ready-queue tests. A fake clock makes ordering and aging deterministic.
#include <gtest/gtest.h>

#include <chrono>
#include <future>
#include <stdexcept>
#include <vector>

#include "scheduler.h"

namespace {

Job make_job(int pid, int priority, int burst = 10) {
    Job job;
    job.pid = pid;
    job.priority = priority;
    job.burst = burst;
    return job;
}

class QueueTest : public ::testing::Test {
protected:
    Scheduler make(Policy policy, int quantum = 10, int aging = 0) {
        return Scheduler({policy, quantum, aging}, [this] { return now; });
    }

    static std::vector<int> drain(Scheduler& scheduler) {
        scheduler.close();
        std::vector<int> order;
        while (auto job = scheduler.get_next()) {
            order.push_back(job->pid);
            scheduler.finish();
        }
        return order;
    }

    double now = 0;
};

TEST_F(QueueTest, FcfsIgnoresPriority) {
    auto s = make(Policy::Fcfs);
    s.submit(make_job(1, 9));
    s.submit(make_job(2, 0));
    s.submit(make_job(3, 5));
    EXPECT_EQ(drain(s), (std::vector<int>{1, 2, 3}));
}

TEST_F(QueueTest, PriorityRunsLowestValueFirstAndBreaksTiesInFifoOrder) {
    auto s = make(Policy::Priority);
    s.submit(make_job(1, 5));
    s.submit(make_job(2, 1));
    s.submit(make_job(3, 5));
    s.submit(make_job(4, 1));
    EXPECT_EQ(drain(s), (std::vector<int>{2, 4, 1, 3}));
}

TEST_F(QueueTest, RoundRobinSendsRequeuedJobToTheBack) {
    auto s = make(Policy::RoundRobin);
    s.submit(make_job(1, 0));
    s.submit(make_job(2, 0));
    s.requeue(*s.get_next());
    EXPECT_EQ(drain(s), (std::vector<int>{2, 1}));
}

TEST_F(QueueTest, TimeSliceDependsOnPolicy) {
    Job job = make_job(1, 0);
    job.remaining = 25;
    EXPECT_EQ(make(Policy::Fcfs).time_slice(job), 25);
    EXPECT_EQ(make(Policy::RoundRobin).time_slice(job), 10);
    EXPECT_EQ(make(Policy::Priority).time_slice(job), 10);
    job.remaining = 4;
    EXPECT_EQ(make(Policy::RoundRobin).time_slice(job), 4);
}

TEST_F(QueueTest, AgingLetsAWaitingJobOvertake) {
    for (const bool aging : {false, true}) {
        now = 0;
        auto s = make(Policy::Priority, 10, aging ? 100 : 0);
        s.submit(make_job(1, 5));
        now = 400;  // Job 1 has been boosted from 5 to 1 if aging is on.
        s.submit(make_job(2, 2));
        EXPECT_EQ(s.get_next()->pid, aging ? 1 : 2);
    }
}

// A fresh top-priority job is always available, so without aging the
// low-priority job never runs.
TEST_F(QueueTest, AgingPreventsStarvation) {
    for (const bool aging : {false, true}) {
        now = 0;
        auto s = make(Policy::Priority, 10, aging ? 20 : 0);
        s.submit(make_job(1, 10));
        s.submit(make_job(2, 0));
        bool ran = false;
        for (int pid = 3; pid < 200 && !ran; ++pid) {
            now += 10;
            s.submit(make_job(pid, 0));
            ran = s.get_next()->pid == 1;
            s.finish();
        }
        EXPECT_EQ(ran, aging);
    }
}

TEST_F(QueueTest, FairSharesCpuByWeight) {
    auto s = make(Policy::Fair);
    s.submit(make_job(1, 0, 1000000));
    s.submit(make_job(2, 3, 1000000));
    double cpu[3] = {};
    for (int i = 0; i < 3000; ++i) {
        Job job = *s.get_next();
        s.charge(job, 10);
        cpu[job.pid] = job.cpu_time;
        s.requeue(job);
    }
    EXPECT_NEAR(cpu[1] / cpu[2], 1.25 * 1.25 * 1.25, 0.02);
}

TEST_F(QueueTest, FairDoesNotLetNewOrWokenJobsMonopolize) {
    auto s = make(Policy::Fair);
    s.submit(make_job(1, 0, 1000000));
    s.submit(make_job(2, 0, 1000000));
    Job sleeper = *s.get_next();
    for (int i = 0; i < 100; ++i) {
        Job job = *s.get_next();
        s.charge(job, 10);
        s.requeue(job);
    }
    s.submit(make_job(3, 0, 1000000));
    s.wake(sleeper);

    int runs[4] = {};
    for (int i = 0; i < 30; ++i) {
        Job job = *s.get_next();
        if (i == 0) EXPECT_EQ(job.pid, sleeper.pid);  // Woken jobs respond first.
        s.charge(job, 10);
        ++runs[job.pid];
        s.requeue(job);
    }
    for (int pid = 1; pid <= 3; ++pid) EXPECT_NEAR(runs[pid], 10, 2) << "pid " << pid;
}

TEST_F(QueueTest, PerCoreWorkersUseTheirOwnQueueThenSteal) {
    Scheduler s({Policy::Fcfs, 10, 0, QueueMode::PerCore}, [this] { return now; }, 2);
    for (int pid = 1; pid <= 4; ++pid) s.submit(make_job(pid, 0));  // 1, 3 | 2, 4
    EXPECT_EQ(s.get_next(1)->pid, 2);
    EXPECT_EQ(s.get_next(1)->pid, 4);
    EXPECT_EQ(s.steals(), 0u);
    EXPECT_EQ(s.get_next(1)->pid, 1);
    EXPECT_EQ(s.steals(), 1u);
    EXPECT_EQ(s.get_next(0)->pid, 3);
}

TEST_F(QueueTest, TimeSliceEndsAtTheNextIoRequest) {
    auto s = make(Policy::Fcfs);
    Job job = make_job(1, 0, 100);
    job.io_every = 7;
    job.io_wait = 5;
    s.submit(job);
    EXPECT_EQ(s.time_slice(*s.get_next()), 7);
}

TEST_F(QueueTest, GetNextWaitsForRunningJobsBeforeReportingDone) {
    auto s = make(Policy::RoundRobin);
    s.submit(make_job(1, 0));
    Job running = *s.get_next();
    s.close();

    // The queue is empty and closed, but job 1 could still come back.
    auto other_worker = std::async(std::launch::async, [&s] { return s.get_next(); });
    EXPECT_EQ(other_worker.wait_for(std::chrono::milliseconds(50)), std::future_status::timeout);

    s.wake(running);
    const auto job = other_worker.get();
    ASSERT_TRUE(job.has_value());
    EXPECT_EQ(job->pid, 1);
    s.finish();
    EXPECT_FALSE(s.get_next().has_value());
}

TEST_F(QueueTest, RejectsInvalidUse) {
    auto s = make(Policy::Fcfs);
    EXPECT_THROW(s.submit(make_job(0, 1)), std::invalid_argument);
    EXPECT_THROW(s.submit(make_job(1, -1)), std::invalid_argument);
    EXPECT_THROW(s.submit(make_job(1, 1, 0)), std::invalid_argument);
    EXPECT_THROW(make(Policy::RoundRobin, 0), std::invalid_argument);
    EXPECT_THROW(make(Policy::Priority, 10, -1), std::invalid_argument);
    s.close();
    EXPECT_THROW(s.submit(make_job(1, 1)), std::logic_error);
}

}  // namespace
