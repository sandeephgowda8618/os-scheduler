# Multithreaded Linux Task Scheduler

This project implements a user-space simulation of a Linux-style task scheduler.  
It models how an operating system manages processes, priorities, and CPU time using multithreading and scheduling algorithms.

## Objectives
- Simulate OS scheduling policies
- Implement ready queues and process control blocks
- Support multiple worker threads (CPU cores)
- Measure performance: throughput, waiting time, turnaround time

## Tech Stack
- C++
- POSIX threads (std::thread, mutex, condition_variable)
- GoogleTest (for unit tests)

## Phase 0 (Jan 11–24)
Current focus:
- Core data structures (Job, Queue)
- Scheduler skeleton
- Single-thread execution
- Design documentation

## Planned Features
- Round Robin
- Priority Scheduling
- Aging
- Starvation prevention
- Benchmarking
- Dockerized build

## How to Build

mkdir build
cd build
cmake ..
make

## Run

./scheduler

## Repo Structure
- src/ → core scheduler logic
- tests/ → unit tests
- scripts/ → job submission & benchmarks
