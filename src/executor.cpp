#include "executor.h"

#include <chrono>
#include <thread>

Outcome SimulatedExecutor::run(Job& job, int slice_ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(slice_ms));
    job.remaining -= slice_ms;
    if (job.remaining == 0) return Outcome::Finished;
    if (job.io_every > 0) {
        job.until_io -= slice_ms;
        if (job.until_io == 0) {
            job.until_io = job.io_every;
            return Outcome::Blocked;
        }
    }
    return Outcome::Expired;
}
