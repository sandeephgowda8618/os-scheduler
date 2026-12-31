#pragma once

#include "job.h"

enum class Outcome {
    Expired,   // Used its whole time slice.
    Blocked,   // Started an I/O request.
    Finished,  // Completed.
};

// What it means to "run" a job. Called by several workers at once, but never
// for the same job at the same time.
class Executor {
public:
    virtual ~Executor() = default;
    virtual Outcome run(Job& job, int slice_ms) = 0;
};

// Sleeps instead of computing, so the number of simulated cores is not limited
// by the number of real ones.
class SimulatedExecutor : public Executor {
public:
    Outcome run(Job& job, int slice_ms) override;
};
