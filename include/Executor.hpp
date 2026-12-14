#ifndef EXECUTOR_HPP
#define EXECUTOR_HPP

#include "Builtins.hpp"
#include "Parser.hpp"

#include <sys/types.h>
#include <vector>

/**
 * @brief Result returned after executing a foreground or background command/pipeline.
 */
struct ExecutionResult {
    bool launched = false;
    bool isBackground = false;
    pid_t pid = -1;
    std::vector<pid_t> pids;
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
 * @brief Executes parsed commands, I/O redirections, and multi-stage pipelines.
 */
class Executor {
public:
    Executor() = default;
    ~Executor() = default;

    /**
     * @brief Executes a single external SimpleCommand in foreground or background.
     */
    ExecutionResult executeSingle(const SimpleCommand& cmd, bool background) const;

    /**
     * @brief Executes a multi-command Pipeline connected with POSIX pipe().
     */
    ExecutionResult executePipeline(const Pipeline& pipeline, BuiltinContext& context) const;

    /**
     * @brief Executes a built-in command with optional I/O redirections,
     *        restoring the shell's original file descriptors via RAII.
     */
    int executeBuiltin(const SimpleCommand& cmd, BuiltinContext& context) const;

    /**
     * @brief Applies <, >, >>, and 2> redirections to the current process.
     * @return true on success, false if opening or duplicating any fd fails.
     */
    static bool applyRedirections(const SimpleCommand& cmd);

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

    static int waitForChild(pid_t pid, bool reportSigpipe = true);
    static int decodeWaitStatus(int status, bool& outSignaled, int& outSignal);
};

#endif // EXECUTOR_HPP
