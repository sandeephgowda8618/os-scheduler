// Schedules real programs.
#include <gtest/gtest.h>
#include <signal.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "process_executor.h"
#include "simulation.h"
#include "workload.h"

namespace {

std::vector<Job> commands(const std::string& text) {
    std::istringstream in(text);
    return read_commands(in);
}

const char* const kBusy = "i=0; while [ $i -lt 60000 ]; do i=$((i+1)); done";

TEST(Process, ReportsExitCodes) {
    const auto jobs = commands("0,exit 3\n0,true\n0,kill -TERM $$\n");
    ProcessExecutor executor(jobs, false);
    const auto result = run_jobs(jobs, {Policy::RoundRobin, 10, 0}, 2, executor);
    ASSERT_EQ(result.jobs.size(), 3u);
    EXPECT_EQ(result.jobs[0].exit_code, 3);
    EXPECT_EQ(result.jobs[1].exit_code, 0);
    EXPECT_EQ(result.jobs[2].exit_code, 128 + SIGTERM);
}

TEST(Process, PreemptsAndResumesPrograms) {
    const auto jobs = commands(std::string("0,") + kBusy + "\n0," + kBusy + "\n");
    ProcessExecutor executor(jobs, false);
    const auto result = run_jobs(jobs, {Policy::RoundRobin, 5, 0}, 1, executor);
    ASSERT_EQ(result.jobs.size(), 2u);
    for (const auto& job : result.jobs) {
        EXPECT_GT(job.slices, 1);
        EXPECT_EQ(job.exit_code, 0);
    }
}

TEST(Process, ProgramDoesNothingUntilScheduled) {
    const std::string marker = ::testing::TempDir() + "scheduler_marker_" + std::to_string(getpid());
    const auto exists = [&] { return access(marker.c_str(), F_OK) == 0; };
    const auto jobs = commands("0,touch '" + marker + "'\n");
    ProcessExecutor executor(jobs, false);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    EXPECT_FALSE(exists());

    Job job = jobs[0];
    EXPECT_EQ(executor.run(job, 5000), Outcome::Finished);
    EXPECT_TRUE(exists());
    std::remove(marker.c_str());
}

TEST(Process, DestructorKillsPrograms) {
    const auto start = std::chrono::steady_clock::now();
    { ProcessExecutor executor(commands("0,sleep 30\n"), false); }
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(10));
}

}  // namespace
