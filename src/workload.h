#pragma once

#include <istream>
#include <string>
#include <vector>

#include "job.h"

// Parses a whole string as an int. Throws std::invalid_argument otherwise.
int parse_int(const std::string& text);

// Reads jobs as CSV lines of "pid,priority,burst[,arrival[,io_every,io_wait]]".
// Blank lines, lines starting with '#', and a header line starting with "pid"
// are skipped.
// Throws std::invalid_argument naming the offending line.
std::vector<Job> read_jobs(std::istream& in);

// Reads commands to run as lines of "priority,command". The command may contain
// commas. Blank lines and lines starting with '#' are skipped. Pids are assigned
// from 1. Throws std::invalid_argument naming the offending line.
std::vector<Job> read_commands(std::istream& in);

// The built-in workload used when no job file is given.
std::vector<Job> demo_jobs();
