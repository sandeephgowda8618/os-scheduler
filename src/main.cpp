#include <exception>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "process_executor.h"
#include "report.h"
#include "simulation.h"
#include "workload.h"

namespace {

const char* const kUsage =
    "Usage: scheduler [options]\n"
    "  --jobs FILE      CSV of pid,priority,burst[,arrival[,io_every,io_wait]]\n"
    "                   in ms; '-' reads stdin (default: a built-in demo)\n"
    "  --commands FILE  run real programs instead, from lines of priority,command\n"
    "  --policy NAME    fcfs, rr, priority or fair (default: priority)\n"
    "  --workers N      number of worker threads, 1-256 (default: 4)\n"
    "  --queues MODE    shared, or percore with work stealing (default: shared)\n"
    "  --quantum MS     time slice, except for fcfs (default: 10)\n"
    "  --aging MS       priority policy: waiting time per boost; 0 = off (default: 50)\n"
    "  --trace          also print every time slice\n"
    "  --csv            print only the summary metrics, as CSV\n"
    "  --json           print the full trace as JSON, for the timeline viewer\n"
    "  --help           show this message\n";

struct Options {
    SchedulerConfig config;
    int workers = 4;
    std::string jobs_file;
    std::string commands_file;
    bool trace = false;
    bool csv = false;
    bool json = false;
    bool help = false;
};

Policy parse_policy(const std::string& name) {
    for (Policy policy : {Policy::Fcfs, Policy::RoundRobin, Policy::Priority, Policy::Fair}) {
        if (name == to_string(policy)) return policy;
    }
    throw std::invalid_argument("unknown policy '" + name + "'");
}

QueueMode parse_queues(const std::string& name) {
    for (QueueMode mode : {QueueMode::Shared, QueueMode::PerCore}) {
        if (name == to_string(mode)) return mode;
    }
    throw std::invalid_argument("unknown queue mode '" + name + "'");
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
        else if (arg == "--commands") options.commands_file = value();
        else if (arg == "--queues") options.config.queues = parse_queues(value());
        else if (arg == "--policy") options.config.policy = parse_policy(value());
        else if (arg == "--workers") options.workers = parse_int(value());
        else if (arg == "--quantum") options.config.quantum = parse_int(value());
        else if (arg == "--aging") options.config.aging_interval = parse_int(value());
        else if (arg == "--trace") options.trace = true;
        else if (arg == "--csv") options.csv = true;
        else if (arg == "--json") options.json = true;
        else if (arg == "--help" || arg == "-h") options.help = true;
        else throw std::invalid_argument("unknown option '" + arg + "'");
    }
    if (options.workers < 1 || options.workers > 256) {
        throw std::invalid_argument("--workers must be between 1 and 256");
    }
    if (!options.jobs_file.empty() && !options.commands_file.empty()) {
        throw std::invalid_argument("--jobs and --commands cannot be combined");
    }
    if (options.csv + options.json + options.trace > 1) {
        throw std::invalid_argument("choose only one of --trace, --csv and --json");
    }
    return options;
}

std::vector<Job> load(const std::string& path, std::vector<Job> (*read)(std::istream&)) {
    if (path == "-") return read(std::cin);
    std::ifstream file(path);
    if (!file) throw std::runtime_error("cannot open '" + path + "'");
    return read(file);
}

std::vector<Job> load_jobs(const Options& options) {
    if (!options.commands_file.empty()) return load(options.commands_file, read_commands);
    if (!options.jobs_file.empty()) return load(options.jobs_file, read_jobs);
    return demo_jobs();
}

SimulationResult run(const Options& options, const std::vector<Job>& jobs) {
    if (options.commands_file.empty()) return simulate(jobs, options.config, options.workers);
    ProcessExecutor::handle_interrupts();
    ProcessExecutor executor(jobs, options.csv || options.json);
    return run_jobs(jobs, options.config, options.workers, executor);
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const Options options = parse_options(argc, argv);
        if (options.help) {
            std::cout << kUsage;
            return 0;
        }
        const std::vector<Job> jobs = load_jobs(options);
        if (jobs.empty()) throw std::invalid_argument("no jobs to run");

        const SimulationResult result = run(options, jobs);
        if (ProcessExecutor::interrupted()) {
            std::cerr << "scheduler: interrupted; all programs were stopped\n";
            return 130;
        }
        if (options.csv) print_csv(options.config, options.workers, result);
        else if (options.json) print_json(options.config, options.workers, result);
        else print_report(options.config, options.workers, result, options.trace);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "scheduler: " << error.what() << "\nTry --help for usage.\n";
        return 1;
    }
}
