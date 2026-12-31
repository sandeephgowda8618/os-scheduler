#include <cstdio>
#include <exception>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "simulation.h"
#include "workload.h"

namespace {

const char* const kUsage =
    "Usage: scheduler [options]\n"
    "  --jobs FILE      CSV of pid,priority,burst[,arrival] in ms; '-' reads stdin\n"
    "                   (default: a built-in demo workload)\n"
    "  --policy NAME    fcfs, rr or priority (default: priority)\n"
    "  --workers N      number of worker threads, 1-256 (default: 4)\n"
    "  --quantum MS     time slice for rr and priority (default: 10)\n"
    "  --aging MS       waiting time per priority boost; 0 = off (default: 50)\n"
    "  --trace          also print every time slice\n"
    "  --csv            print only the summary metrics, as CSV\n"
    "  --help           show this message\n";

struct Options {
    SchedulerConfig config;
    int workers = 4;
    std::string jobs_file;
    bool trace = false;
    bool csv = false;
    bool help = false;
};

Policy parse_policy(const std::string& name) {
    for (Policy policy : {Policy::Fcfs, Policy::RoundRobin, Policy::Priority}) {
        if (name == to_string(policy)) return policy;
    }
    throw std::invalid_argument("unknown policy '" + name + "'");
}

Options parse_options(int argc, char** argv) {
    Options options;
    const std::vector<std::string> args(argv + 1, argv + argc);
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
        const auto value = [&]() -> const std::string& {
            if (i + 1 >= args.size()) throw std::invalid_argument(arg + " needs a value");
            return args[++i];
        };
        if (arg == "--jobs") options.jobs_file = value();
        else if (arg == "--policy") options.config.policy = parse_policy(value());
        else if (arg == "--workers") options.workers = parse_int(value());
        else if (arg == "--quantum") options.config.quantum = parse_int(value());
        else if (arg == "--aging") options.config.aging_interval = parse_int(value());
        else if (arg == "--trace") options.trace = true;
        else if (arg == "--csv") options.csv = true;
        else if (arg == "--help" || arg == "-h") options.help = true;
        else throw std::invalid_argument("unknown option '" + arg + "'");
    }
    if (options.workers < 1 || options.workers > 256) {
        throw std::invalid_argument("--workers must be between 1 and 256");
    }
    return options;
}

std::vector<Job> load_jobs(const std::string& path) {
    if (path.empty()) return demo_jobs();
    if (path == "-") return read_jobs(std::cin);
    std::ifstream file(path);
    if (!file) throw std::runtime_error("cannot open '" + path + "'");
    return read_jobs(file);
}

void print_csv(const Options& options, const SimulationResult& result) {
    const Metrics& m = result.metrics;
    std::printf("policy,workers,jobs,makespan_ms,throughput_jobs_per_s,utilization,"
                "avg_waiting_ms,avg_turnaround_ms,avg_response_ms\n");
    std::printf("%s,%d,%zu,%.2f,%.2f,%.4f,%.2f,%.2f,%.2f\n",
                to_string(options.config.policy).c_str(), options.workers, result.jobs.size(),
                m.makespan, m.throughput, m.utilization, m.avg_waiting, m.avg_turnaround,
                m.avg_response);
}

void print_report(const Options& options, const SimulationResult& result) {
    std::printf("Policy: %s   Workers: %d", to_string(options.config.policy).c_str(), options.workers);
    if (options.config.policy != Policy::Fcfs) std::printf("   Quantum: %d ms", options.config.quantum);
    if (options.config.policy == Policy::Priority) {
        if (options.config.aging_interval > 0) std::printf("   Aging: %d ms", options.config.aging_interval);
        else std::printf("   Aging: off");
    }
    std::printf("\n\n");

    if (options.trace) {
        std::printf("%10s %10s %7s %6s\n", "start", "end", "worker", "pid");
        for (const auto& s : result.slices) {
            std::printf("%10.1f %10.1f %7d %6d\n", s.start, s.end, s.worker, s.pid);
        }
        std::printf("\n");
    }

    std::printf("%6s %9s %7s %8s %7s %10s %10s %12s\n", "pid", "priority", "burst", "arrival",
                "slices", "response", "waiting", "turnaround");
    for (const auto& job : result.jobs) {
        std::printf("%6d %9d %7d %8d %7d %10.1f %10.1f %12.1f\n", job.pid, job.priority, job.burst,
                    job.arrival, job.slices, job.response(), job.waiting(), job.turnaround());
    }

    const Metrics& m = result.metrics;
    std::printf("\nMakespan:        %.1f ms\n", m.makespan);
    std::printf("Throughput:      %.1f jobs/s\n", m.throughput);
    std::printf("Utilization:     %.1f%%\n", m.utilization * 100);
    std::printf("Avg response:    %.1f ms\n", m.avg_response);
    std::printf("Avg waiting:     %.1f ms\n", m.avg_waiting);
    std::printf("Avg turnaround:  %.1f ms\n", m.avg_turnaround);
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const Options options = parse_options(argc, argv);
        if (options.help) {
            std::cout << kUsage;
            return 0;
        }
        const std::vector<Job> jobs = load_jobs(options.jobs_file);
        if (jobs.empty()) throw std::invalid_argument("no jobs to run");

        const SimulationResult result = simulate(jobs, options.config, options.workers);
        if (options.csv) print_csv(options, result);
        else print_report(options, result);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "scheduler: " << error.what() << "\nTry --help for usage.\n";
        return 1;
    }
}
