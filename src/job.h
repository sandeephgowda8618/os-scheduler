#pragma once

// A simulated process control block. All times are in milliseconds.
// Timestamps are measured from the start of the simulation.
struct Job {
    int pid = 0;
    int priority = 0;  // Lower value = higher priority; 0 is the highest.
    int burst = 0;     // Total CPU time the job needs.
    int arrival = 0;   // When the job should enter the system.

    // Filled in while the job is being scheduled.
    int remaining = 0;          // CPU time still needed.
    int slices = 0;             // Times the job was given a CPU.
    double submit_time = 0;     // When it actually entered the ready queue.
    double start_time = -1;     // When it first got a CPU.
    double finish_time = -1;    // When it completed.
    double cpu_time = 0;        // Measured time spent on a CPU.

    double turnaround() const { return finish_time - submit_time; }
    double response() const { return start_time - submit_time; }
    double waiting() const { return turnaround() - cpu_time; }
};
