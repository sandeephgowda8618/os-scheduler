#include "process_executor.h"

#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <system_error>
#include <thread>

namespace {

std::atomic<bool> g_interrupted{false};
static_assert(std::atomic<bool>::is_always_lock_free, "needed in a signal handler");

int exit_code(int status) {
    // Shell convention: 128 + signal number for a program killed by a signal.
    return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : WEXITSTATUS(status);
}

pid_t wait_retrying(pid_t pid, int* status, int options) {
    pid_t result;
    do {
        result = waitpid(pid, status, options);
    } while (result < 0 && errno == EINTR);
    return result;
}

// Runs in the child process, so only async-signal-safe calls are allowed.
[[noreturn]] void run_child(const char* command, bool output_to_stderr) {
    setpgid(0, 0);
    const int null = open("/dev/null", O_RDONLY);
    if (null >= 0) dup2(null, STDIN_FILENO);
    if (output_to_stderr) dup2(STDERR_FILENO, STDOUT_FILENO);
    raise(SIGSTOP);  // Wait here for the first time slice.
    execl("/bin/sh", "sh", "-c", command, static_cast<char*>(nullptr));
    _exit(127);
}

}  // namespace

ProcessExecutor::ProcessExecutor(const std::vector<Job>& jobs, bool output_to_stderr) {
    std::fflush(nullptr);
    children_.reserve(jobs.size());
    for (const auto& job : jobs) {
        const pid_t child = fork();
        if (child < 0) {
            const int error = errno;
            kill_all();
            throw std::system_error(error, std::generic_category(), "fork");
        }
        if (child == 0) run_child(job.command.c_str(), output_to_stderr);
        children_.push_back(child);
        int status = 0;
        wait_retrying(child, &status, WUNTRACED);  // Until it has paused itself.
        if (!WIFSTOPPED(status)) {
            children_.back() = 0;
            kill_all();
            throw std::runtime_error("a program exited before it could be scheduled");
        }
    }
}

ProcessExecutor::~ProcessExecutor() { kill_all(); }

void ProcessExecutor::kill_all() {
    for (pid_t& child : children_) {
        if (child == 0) continue;
        kill(-child, SIGKILL);
        wait_retrying(child, nullptr, 0);
        child = 0;
    }
}

Outcome ProcessExecutor::run(Job& job, int slice_ms) {
    using std::chrono::steady_clock;
    pid_t& child = children_.at(static_cast<std::size_t>(job.pid - 1));
    const auto deadline = steady_clock::now() + std::chrono::milliseconds(slice_ms);
    int status = 0;

    kill(-child, SIGCONT);
    while (true) {
        if (interrupted()) kill(-child, SIGKILL);

        // There is no portable way to wait for a process with a timeout.
        pid_t exited = wait_retrying(child, &status, WNOHANG);
        if (exited == 0 && !interrupted() && steady_clock::now() >= deadline) {
            kill(-child, SIGSTOP);
            // Signals are asynchronous: do not free this core until the program
            // has really stopped. It may also exit first.
            wait_retrying(child, &status, WUNTRACED);
            if (WIFSTOPPED(status)) return Outcome::Expired;
            exited = child;
        }
        if (exited == child) {
            job.exit_code = exit_code(status);
            child = 0;
            return Outcome::Finished;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

void ProcessExecutor::handle_interrupts() {
    struct sigaction action = {};
    action.sa_handler = [](int) { g_interrupted = true; };
    sigemptyset(&action.sa_mask);
    sigaction(SIGINT, &action, nullptr);
    sigaction(SIGTERM, &action, nullptr);
}

bool ProcessExecutor::interrupted() { return g_interrupted; }
