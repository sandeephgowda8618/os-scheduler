#include "report.h"

#include <cstdio>
#include <string>

namespace {

std::string json_string(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {
            char escaped[8];
            std::snprintf(escaped, sizeof escaped, "\\u%04x", static_cast<unsigned>(c));
            out += escaped;
        } else {
            out += c;
        }
    }
    return out + '"';
}

}  // namespace

void print_csv(const SchedulerConfig& config, int workers, const SimulationResult& result) {
    const Metrics& m = result.metrics;
    std::printf("policy,queues,workers,jobs,makespan_ms,throughput_jobs_per_s,utilization,"
                "avg_waiting_ms,avg_turnaround_ms,avg_response_ms,steals\n");
    std::printf("%s,%s,%d,%zu,%.2f,%.2f,%.4f,%.2f,%.2f,%.2f,%zu\n",
                to_string(config.policy).c_str(), to_string(config.queues).c_str(), workers,
                result.jobs.size(),
                m.makespan, m.throughput, m.utilization, m.avg_waiting, m.avg_turnaround,
                m.avg_response, result.steals);
}

void print_report(const SchedulerConfig& config, int workers, const SimulationResult& result,
                  bool trace) {
    std::printf("Policy: %s   Workers: %d   Queues: %s", to_string(config.policy).c_str(), workers,
                to_string(config.queues).c_str());
    if (config.policy != Policy::Fcfs) std::printf("   Quantum: %d ms", config.quantum);
    if (config.policy == Policy::Priority) {
        if (config.aging_interval > 0) std::printf("   Aging: %d ms", config.aging_interval);
        else std::printf("   Aging: off");
    }
    std::printf("\n\n");

    if (trace) {
        std::printf("%10s %10s %7s %6s\n", "start", "end", "worker", "pid");
        for (const auto& s : result.slices) {
            std::printf("%10.1f %10.1f %7d %6d\n", s.start, s.end, s.worker, s.pid);
        }
        std::printf("\n");
    }

    const bool processes = !result.jobs.empty() && !result.jobs.front().command.empty();
    std::printf("%6s %9s %7s %8s %7s %10s %10s %10s %12s%s\n", "pid", "priority", "burst", "arrival",
                "slices", "response", "waiting", "blocked", "turnaround",
                processes ? "  exit  command" : "");
    for (const auto& job : result.jobs) {
        const std::string burst = job.burst == kUnknownBurst ? "-" : std::to_string(job.burst);
        std::printf("%6d %9d %7s %8d %7d %10.1f %10.1f %10.1f %12.1f", job.pid, job.priority,
                    burst.c_str(), job.arrival, job.slices, job.response(), job.waiting(),
                    job.io_time, job.turnaround());
        if (processes) std::printf("  %4d  %s", job.exit_code, job.command.c_str());
        std::printf("\n");
    }

    const Metrics& m = result.metrics;
    std::printf("\nMakespan:        %.1f ms\n", m.makespan);
    std::printf("Throughput:      %.1f jobs/s\n", m.throughput);
    std::printf("Utilization:     %.1f%%\n", m.utilization * 100);
    std::printf("Avg response:    %.1f ms\n", m.avg_response);
    std::printf("Avg waiting:     %.1f ms\n", m.avg_waiting);
    std::printf("Avg turnaround:  %.1f ms\n", m.avg_turnaround);
    if (config.queues == QueueMode::PerCore) std::printf("Steals:          %zu\n", result.steals);
}

void print_json(const SchedulerConfig& config, int workers, const SimulationResult& result) {
    std::printf("{\"policy\":\"%s\",\"queues\":\"%s\",\"workers\":%d,\"quantum\":%d,\"aging\":%d,\n",
                to_string(config.policy).c_str(), to_string(config.queues).c_str(), workers,
                config.quantum, config.aging_interval);

    const char* separator = "";
    std::printf("\"jobs\":[");
    for (const auto& job : result.jobs) {
        const std::string burst = job.burst == kUnknownBurst ? "null" : std::to_string(job.burst);
        std::printf("%s{\"pid\":%d,\"priority\":%d,\"burst\":%s,\"submit\":%.2f,\"finish\":%.2f,"
                    "\"response\":%.2f,\"waiting\":%.2f,\"blocked\":%.2f,\"turnaround\":%.2f,"
                    "\"command\":%s}",
                    separator, job.pid, job.priority, burst.c_str(), job.submit_time,
                    job.finish_time, job.response(), job.waiting(), job.io_time, job.turnaround(),
                    json_string(job.command).c_str());
        separator = ",\n";
    }

    // Compact arrays, since there can be thousands of these.
    separator = "";
    std::printf("],\n\"slices\":[");  // worker, pid, start, end
    for (const auto& s : result.slices) {
        std::printf("%s[%d,%d,%.2f,%.2f]", separator, s.worker, s.pid, s.start, s.end);
        separator = ",";
    }
    separator = "";
    std::printf("],\n\"io\":[");  // pid, start, end
    for (const auto& w : result.io_waits) {
        std::printf("%s[%d,%.2f,%.2f]", separator, w.pid, w.start, w.end);
        separator = ",";
    }

    const Metrics& m = result.metrics;
    std::printf("],\n\"metrics\":{\"makespan\":%.2f,\"throughput\":%.2f,\"utilization\":%.4f,"
                "\"response\":%.2f,\"waiting\":%.2f,\"turnaround\":%.2f,\"steals\":%zu}}\n",
                m.makespan, m.throughput, m.utilization, m.avg_response, m.avg_waiting,
                m.avg_turnaround, result.steals);
}
