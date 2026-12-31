#pragma once

#include <limits>
#include <string>

// Burst of a job whose length is not known in advance, such as a real process.
constexpr int kUnknownBurst = std::numeric_limits<int>::max();

// A process control block. All times are in milliseconds. Timestamps are
// measured from the start of the run.
struct Job {
    int pid = 0;
    int priority = 0;  // Lower value = higher priority; 0 is the highest.
    int burst = 0;     // Total CPU time the job needs.
    int arrival = 0;   // When the job should enter the system.
    int io_every = 0;  // CPU time between I/O requests; 0 = no I/O.
    int io_wait = 0;   // How long each I/O request blocks the job.
    std::string command;  // Shell command, for real processes only.

    // Filled in while the job is being scheduled.
    int remaining = 0;          // CPU time still needed.
    int until_io = 0;           // CPU time left before the next I/O request.
    int slices = 0;             // Times the job was given a CPU.
    int last_worker = 0;        // Where it last ran, or was first queued.
    int exit_code = 0;          // For real processes only.
    double vruntime = 0;        // CPU time scaled by priority (Fair policy).
    double submit_time = 0;     // When it actually entered the ready queue.
    double start_time = -1;     // When it first got a CPU.
    double finish_time = -1;    // When it completed.
    double cpu_time = 0;        // Measured time spent on a CPU.
    double io_time = 0;         // Measured time spent blocked on I/O.

    double turnaround() const { return finish_time - submit_time; }
    double response() const { return start_time - submit_time; }
    double waiting() const { return turnaround() - cpu_time - io_time; }
};
