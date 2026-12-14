#ifndef EXECUTOR_HPP
#define EXECUTOR_HPP

#include "Builtins.hpp"
#include "JobManager.hpp"
#include "Parser.hpp"

#include <string>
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
 * @brief Executes parsed commands, I/O redirections, built-ins, and pipelines.
 */
class Executor {
public:
    Executor() = default;
    ~Executor() = default;

    /**
     * @brief Executes a single external SimpleCommand in foreground or background.
     */
    ExecutionResult executeSingle(const SimpleCommand& cmd,
                                  bool background,
                                  JobManager* jobManager = nullptr,
                                  const std::string& rawCommand = "") const;

    /**
     * @brief Executes a multi-command Pipeline connected with POSIX pipe().
     */
    ExecutionResult executePipeline(const Pipeline& pipeline,
                                    BuiltinContext& context,
                                    JobManager& jobManager,
                                    const std::string& rawCommand = "") const;

    /**
     * @brief Executes a chain of pipelines separated by && and ||.
     */
    int executeChain(const std::vector<PipelineEntry>& chain,
                     BuiltinContext& context,
                     JobManager& jobManager,
                     const std::string& rawCommand = "") const;

    /**
     * @brief Executes a built-in or process-manager command with optional I/O redirections,
     *        restoring the shell's original file descriptors via RAII.
     */
    int executeInShell(const SimpleCommand& cmd,
                       BuiltinContext& context,
                       JobManager& jobManager) const;

    /**
     * @brief Applies <, >, >>, and 2> redirections to the current process.
     * @return true on success, false if opening or duplicating any fd fails.
     */
    static bool applyRedirections(const SimpleCommand& cmd);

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

    static bool isShellHandledCommand(const std::string& name);
    static int runShellHandledCommand(const SimpleCommand& cmd,
                                      BuiltinContext& context,
                                      JobManager& jobManager);
    static int waitForChild(pid_t pid, bool reportSigpipe = true);
    static int decodeWaitStatus(int status, bool& outSignaled, int& outSignal);
};

#endif // EXECUTOR_HPP
