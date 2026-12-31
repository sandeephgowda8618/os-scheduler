#pragma once

#include "scheduler.h"
#include "simulation.h"

// Each function writes the results of a run to stdout.
void print_report(const SchedulerConfig& config, int workers, const SimulationResult& result,
                  bool trace);
void print_csv(const SchedulerConfig& config, int workers, const SimulationResult& result);
void print_json(const SchedulerConfig& config, int workers, const SimulationResult& result);
