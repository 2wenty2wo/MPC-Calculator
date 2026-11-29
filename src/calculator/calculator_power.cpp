// SPDX-License-Identifier: AGPL-3.0-only
#include "calculator/calculator_power.h"
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <spawn.h>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

extern char** environ;

namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

int poll_child(pid_t child, Clock::time_point deadline) {
    do {
        int status;
        const auto waited = waitpid(child, &status, WNOHANG);
        if (waited == child) return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
        if (waited < 0 && errno != EINTR) return 1;
        std::this_thread::sleep_for(10ms);
    } while (Clock::now() < deadline);
    return -1;
}

int wait_for(pid_t child, Clock::time_point deadline) {
    const auto status = poll_child(child, deadline);
    if (status >= 0) return status;
    kill(child, SIGKILL);
    poll_child(child, Clock::now() + 100ms);
    return 1;
}

std::string system_state(const char* systemctl, Clock::time_point deadline) {
    int fd[2];
    if (pipe2(fd, O_CLOEXEC | O_NONBLOCK) != 0) return {};
    posix_spawn_file_actions_t actions;
    pid_t child;
    int error = posix_spawn_file_actions_init(&actions);
    if (error == 0) {
        char command[] = "systemctl", query[] = "is-system-running";
        char* args[] = {command, query, nullptr};
        error = posix_spawn_file_actions_adddup2(&actions, fd[1], STDOUT_FILENO);
        if (error == 0) error = posix_spawn(&child, systemctl, &actions, nullptr, args, environ);
        posix_spawn_file_actions_destroy(&actions);
    }
    close(fd[1]);
    char state[64] {};
    if (error == 0) {
        wait_for(child, deadline); // stopping and offline deliberately have a nonzero exit status.
        ssize_t count;
        do { count = read(fd[0], state, sizeof(state) - 1); } while (count < 0 && errno == EINTR);
        if (count < 0) state[0] = '\0';
    }
    close(fd[0]);
    return std::string(state, std::strcspn(state, "\r\n"));
}
} // namespace

int finish_calculator_session(int runtime_status, CalculatorExit action, const char* systemctl) {
    if (runtime_status || action != CalculatorExit::TurnOff) return runtime_status;
    // run_app has released the hardware. Keep this process alive until shutdown
    // owns service teardown, so restore-stock does not briefly start Akai.
    const auto deadline = Clock::now() + 5s;
    char command[] = "systemctl", option[] = "--no-block", target[] = "poweroff";
    char* args[] = {command, option, target, nullptr};
    pid_t child;
    if (posix_spawn(&child, systemctl, nullptr, nullptr, args, environ) != 0 || wait_for(child, deadline) != 0) {
        std::fputs("MPC Calculator: poweroff request failed\n", stderr);
        return 0; // Let the launcher recover normally.
    }

    while (Clock::now() < deadline) {
        const auto state = system_state(systemctl, deadline);
        if (state == "stopping" || state == "offline") return 0;
        std::this_thread::sleep_for(50ms);
    }
    std::fputs("MPC Calculator: shutdown did not begin\n", stderr);
    return 0;
}
