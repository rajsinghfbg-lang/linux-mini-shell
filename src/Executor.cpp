#include "Executor.hpp"

#include <cerrno>
#include <cstring>
#include <iostream>
#include <sys/wait.h>
#include <unistd.h>

ExecutionResult Executor::executeSingle(const SimpleCommand& cmd, bool background) const {
    ExecutionResult result;
    result.isBackground = background;

    if (cmd.args.empty()) {
        return result;
    }

    // Build a NULL-terminated argv array for execvp() before fork()
    // so the child performs no C++ heap allocations between fork() and execvp().
    std::vector<char*> argv;
    argv.reserve(cmd.args.size() + 1);
    for (const std::string& arg : cmd.args) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);

    // Flush parent stdio buffers before fork() so buffered output is not duplicated in the child.
    std::cout.flush();
    std::cerr.flush();

    const pid_t pid = fork();
    if (pid < 0) {
        std::cerr << "mini-shell: fork failed: " << std::strerror(errno) << '\n';
        lastExitStatus_ = 1;
        result.exitStatus = 1;
        return result;
    }

    if (pid == 0) {
        // --- Child Process ---
        execvp(argv[0], argv.data());

        // execvp() only returns if an error occurred.
        const int err = errno;
        if (err == ENOENT) {
            std::cerr << "mini-shell: " << cmd.args[0] << ": command not found\n";
            _exit(127);
        }
        std::cerr << "mini-shell: " << cmd.args[0] << ": "
                  << std::strerror(err) << '\n';
        _exit(err == EACCES ? 126 : 127);
    }

    // --- Parent Process ---
    result.launched = true;
    result.pid = pid;

    if (background) {
        std::cout << "[bg] Started PID " << pid
                  << " (PPID " << getpid() << "): " << cmd.args[0] << '\n';
        result.exitStatus = 0;
        return result;
    }

    const int status = waitForChild(pid);
    lastExitStatus_ = status;
    result.exitStatus = status;
    return result;
}

std::vector<ReapedProcess> Executor::reapFinishedChildren() const {
    std::vector<ReapedProcess> reaped;
    int rawStatus = 0;
    pid_t pid = 0;

    while ((pid = waitpid(-1, &rawStatus, WNOHANG)) > 0) {
        ReapedProcess info;
        info.pid = pid;
        info.exitStatus = decodeWaitStatus(rawStatus, info.signaled, info.termSignal);
        reaped.push_back(info);
    }

    // ECHILD simply means there are no child processes left to reap.
    if (pid < 0 && errno != ECHILD) {
        std::cerr << "mini-shell: waitpid(WNOHANG) error: "
                  << std::strerror(errno) << '\n';
    }

    return reaped;
}

int Executor::waitForChild(pid_t pid) {
    int rawStatus = 0;
    while (waitpid(pid, &rawStatus, 0) < 0) {
        if (errno == EINTR) {
            continue;
        }
        std::cerr << "mini-shell: waitpid failed: " << std::strerror(errno) << '\n';
        return 1;
    }

    bool signaled = false;
    int termSignal = 0;
    const int exitCode = decodeWaitStatus(rawStatus, signaled, termSignal);
    if (signaled) {
        std::cerr << "Process " << pid << " terminated by signal " << termSignal << '\n';
    }
    return exitCode;
}

int Executor::decodeWaitStatus(int status, bool& outSignaled, int& outSignal) {
    outSignaled = false;
    outSignal = 0;

    if (WIFEXITED(status)) {
        return WEXITSTATUS(status);
    }
    if (WIFSIGNALED(status)) {
        outSignaled = true;
        outSignal = WTERMSIG(status);
        return 128 + outSignal;
    }
    return 1;
}
