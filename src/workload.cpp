#include "workload.h"

#include <charconv>
#include <sstream>
#include <stdexcept>

#include "scheduler.h"

namespace {

std::string trim(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string::npos) return "";
    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

Job parse_job(const std::string& line) {
    std::vector<int> fields;
    std::istringstream stream(line);
    std::string field;
    while (std::getline(stream, field, ',')) fields.push_back(parse_int(trim(field)));
    const bool complete = fields.size() == 3 || fields.size() == 4 || fields.size() == 6;
    if (!complete || line.back() == ',') {
        throw std::invalid_argument("expected pid,priority,burst[,arrival[,io_every,io_wait]]");
    }

    Job job;
    job.pid = fields[0];
    job.priority = fields[1];
    job.burst = fields[2];
    if (fields.size() > 3) job.arrival = fields[3];
    if (fields.size() > 4) {
        job.io_every = fields[4];
        job.io_wait = fields[5];
    }
    validate(job);
    return job;
}

}  // namespace

int parse_int(const std::string& text) {
    int value = 0;
    const char* end = text.data() + text.size();
    const auto [stop, error] = std::from_chars(text.data(), end, value);
    if (error != std::errc() || stop != end) {
        throw std::invalid_argument("'" + text + "' is not a valid integer");
    }
    return value;
}

std::vector<Job> read_jobs(std::istream& in) {
    std::vector<Job> jobs;
    std::string line;
    for (int number = 1; std::getline(in, line); ++number) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line.rfind("pid", 0) == 0) continue;
        try {
            jobs.push_back(parse_job(line));
        } catch (const std::invalid_argument& error) {
            throw std::invalid_argument("line " + std::to_string(number) + ": " + error.what());
        }
    }
    return jobs;
}

std::vector<Job> read_commands(std::istream& in) {
    std::vector<Job> jobs;
    std::string line;
    for (int number = 1; std::getline(in, line); ++number) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        try {
            const auto comma = line.find(',');
            if (comma == std::string::npos) throw std::invalid_argument("expected priority,command");
            Job job;
            job.pid = static_cast<int>(jobs.size()) + 1;
            job.priority = parse_int(trim(line.substr(0, comma)));
            job.burst = kUnknownBurst;
            job.command = trim(line.substr(comma + 1));
            if (job.command.empty()) throw std::invalid_argument("the command is empty");
            validate(job);
            jobs.push_back(job);
        } catch (const std::invalid_argument& error) {
            throw std::invalid_argument("line " + std::to_string(number) + ": " + error.what());
        }
    }
    return jobs;
}

std::vector<Job> demo_jobs() {
    const int table[][4] = {
        // pid, priority, burst, arrival
        {1, 5, 100, 0}, {2, 1, 60, 0},  {3, 3, 80, 10}, {4, 0, 30, 20},
        {5, 8, 40, 20}, {6, 2, 70, 40}, {7, 4, 50, 60}, {8, 1, 20, 80},
    };
    std::vector<Job> jobs;
    for (const auto& row : table) {
        Job job;
        job.pid = row[0];
        job.priority = row[1];
        job.burst = row[2];
        job.arrival = row[3];
        jobs.push_back(job);
    }
    return jobs;
}
