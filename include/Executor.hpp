#ifndef EXECUTOR_HPP
#define EXECUTOR_HPP

#include "Parser.hpp"

#include <sys/types.h>
#include <vector>

/**
 * @brief Result returned after executing a foreground or background command.
 */
struct ExecutionResult {
    bool launched = false;
    bool isBackground = false;
    pid_t pid = -1;
    int exitStatus = 0;
};

/**
 * @brief Summary of a reaped background child process.
 */
struct ReapedProcess {
    pid_t pid = -1;
    int exitStatus = 0;
    bool signaled = false;
    int termSignal = 0;
};

/**
 * @brief Executes parsed commands using POSIX process creation system calls.
 */
class Executor {
public:
    Executor() = default;
    ~Executor() = default;

    /**
     * @brief Executes a single SimpleCommand in foreground or background.
     */
    ExecutionResult executeSingle(const SimpleCommand& cmd, bool background) const;

    /**
     * @brief Reaps any finished child processes without blocking (prevents zombies).
     */
    std::vector<ReapedProcess> reapFinishedChildren() const;

    /**
     * @brief Returns the last foreground command exit status.
     */
    int lastExitStatus() const { return lastExitStatus_; }

    /**
     * @brief Updates the stored last exit status.
     */
    void setLastExitStatus(int status) { lastExitStatus_ = status; }

private:
    mutable int lastExitStatus_ = 0;

    static int waitForChild(pid_t pid);
    static int decodeWaitStatus(int status, bool& outSignaled, int& outSignal);
};

#endif // EXECUTOR_HPP
