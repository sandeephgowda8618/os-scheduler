#pragma once

#include <istream>
#include <string>
#include <vector>

#include "job.h"

// Parses a whole string as an int. Throws std::invalid_argument otherwise.
int parse_int(const std::string& text);

// Reads jobs as CSV lines of "pid,priority,burst[,arrival]". Blank lines, lines
// starting with '#', and a header line starting with "pid" are skipped.
// Throws std::invalid_argument naming the offending line.
std::vector<Job> read_jobs(std::istream& in);

// The built-in workload used when no job file is given.
std::vector<Job> demo_jobs();
