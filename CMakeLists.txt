cmake_minimum_required(VERSION 3.14)
project(os_scheduler LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(BUILD_TESTING "Build the unit tests (needs GoogleTest)" ON)

find_package(Threads REQUIRED)

add_library(scheduler_core
  src/executor.cpp
  src/io_device.cpp
  src/process_executor.cpp
  src/run_queue.cpp
  src/scheduler.cpp
  src/simulation.cpp
  src/worker.cpp
  src/workload.cpp)
target_include_directories(scheduler_core PUBLIC src)
target_link_libraries(scheduler_core PUBLIC Threads::Threads)
target_compile_options(scheduler_core PRIVATE -Wall -Wextra -Wpedantic)

add_executable(scheduler src/main.cpp src/report.cpp)
target_link_libraries(scheduler PRIVATE scheduler_core)
target_compile_options(scheduler PRIVATE -Wall -Wextra -Wpedantic)

add_executable(bench_queues bench/bench_queues.cpp)
target_link_libraries(bench_queues PRIVATE scheduler_core)

if(BUILD_TESTING)
  enable_testing()

  find_package(GTest QUIET)
  if(NOT GTest_FOUND)
    message(STATUS "GoogleTest not installed; downloading it")
    include(FetchContent)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(googletest
      URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
      URL_HASH SHA256=7b42b4d6ed48810c5362c265a17faebe90dc2373c885e5216439d37927f02926)
    FetchContent_MakeAvailable(googletest)
  endif()

  foreach(test test_process test_queue test_simulation test_workload)
    add_executable(${test} tests/${test}.cpp)
    target_link_libraries(${test} PRIVATE scheduler_core GTest::gtest_main)
    add_test(NAME ${test} COMMAND ${test})
    set_tests_properties(${test} PROPERTIES TIMEOUT 60)
  endforeach()
endif()
