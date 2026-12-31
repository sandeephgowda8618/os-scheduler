#pragma once

#include <sys/types.h>

#include <vector>

#include "executor.h"

// Runs real programs, using SIGCONT and SIGSTOP to give them the CPU and take it
// away. Each command runs under /bin/sh in its own process group.
class ProcessExecutor : public Executor {
public:
    // Starts every job's command, paused. Job pids must be 1..n, in order.
    // Construct this before starting any threads, because it calls fork().
    // `output_to_stderr` keeps the programs' output away from our stdout.
    ProcessExecutor(const std::vector<Job>& jobs, bool output_to_stderr);

    // Kills whatever is still running.
    ~ProcessExecutor() override;

    ProcessExecutor(const ProcessExecutor&) = delete;
    ProcessExecutor& operator=(const ProcessExecutor&) = delete;

    Outcome run(Job& job, int slice_ms) override;

    // Makes Ctrl-C and SIGTERM kill the programs instead of leaving them paused.
    static void handle_interrupts();
    static bool interrupted();

private:
    void kill_all();

    std::vector<pid_t> children_;  // Indexed by job pid - 1; 0 once reaped.
};
