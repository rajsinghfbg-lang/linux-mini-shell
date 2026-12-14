#include "Executor.hpp"
#include "ProcessManager.hpp"
#include "SignalHandler.hpp"

#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <sys/wait.h>
#include <unistd.h>

namespace {

/**
 * @brief RAII wrapper for a POSIX file descriptor. Automatically closes on scope exit.
 */
class UniqueFd {
public:
    explicit UniqueFd(int fd = -1) : fd_(fd) {}
    ~UniqueFd() { reset(); }

    UniqueFd(const UniqueFd&) = delete;
    UniqueFd& operator=(const UniqueFd&) = delete;

    UniqueFd(UniqueFd&& other) noexcept : fd_(other.release()) {}
    UniqueFd& operator=(UniqueFd&& other) noexcept {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }

    int get() const { return fd_; }
    bool valid() const { return fd_ >= 0; }

    int release() {
        const int tmp = fd_;
        fd_ = -1;
        return tmp;
    }

    void reset(int newFd = -1) {
        if (fd_ >= 0) {
            close(fd_);
        }
        fd_ = newFd;
    }

private:
    int fd_;
};

/**
 * @brief Saves STDIN/STDOUT/STDERR before built-in redirection and restores them on exit.
 */
class StdFdRestorer {
public:
    StdFdRestorer(bool saveIn, bool saveOut, bool saveErr) {
        if (saveIn) {
            savedIn_.reset(dup(STDIN_FILENO));
            if (!savedIn_.valid()) {
                ok_ = false;
            }
        }
        if (ok_ && saveOut) {
            savedOut_.reset(dup(STDOUT_FILENO));
            if (!savedOut_.valid()) {
                ok_ = false;
            }
        }
        if (ok_ && saveErr) {
            savedErr_.reset(dup(STDERR_FILENO));
            if (!savedErr_.valid()) {
                ok_ = false;
            }
        }
    }

    ~StdFdRestorer() {
        std::cout.flush();
        std::cerr.flush();
        if (savedIn_.valid()) {
            dup2(savedIn_.get(), STDIN_FILENO);
        }
        if (savedOut_.valid()) {
            dup2(savedOut_.get(), STDOUT_FILENO);
        }
        if (savedErr_.valid()) {
            dup2(savedErr_.get(), STDERR_FILENO);
        }
    }

    StdFdRestorer(const StdFdRestorer&) = delete;
    StdFdRestorer& operator=(const StdFdRestorer&) = delete;

    bool ok() const { return ok_; }

private:
    UniqueFd savedIn_;
    UniqueFd savedOut_;
    UniqueFd savedErr_;
    bool ok_ = true;
};

bool dupFdToTarget(int srcFd, int targetFd, const std::string& label) {
    if (srcFd == targetFd) {
        return true;
    }
    while (dup2(srcFd, targetFd) < 0) {
        if (errno == EINTR) {
            continue;
        }
        std::cerr << "mini-shell: dup2 failed for " << label << ": "
                  << std::strerror(errno) << '\n';
        return false;
    }
    return true;
}

bool redirectFileToFd(const std::string& path, int flags, mode_t mode, int targetFd) {
    UniqueFd fd(open(path.c_str(), flags, mode));
    if (!fd.valid()) {
        std::cerr << "mini-shell: " << path << ": " << std::strerror(errno) << '\n';
        return false;
    }

    if (fd.get() != targetFd) {
        if (!dupFdToTarget(fd.get(), targetFd, path)) {
            return false;
        }
    } else {
        fd.release();
    }

    return true;
}

std::vector<char*> buildArgv(const SimpleCommand& cmd) {
    std::vector<char*> argv;
    argv.reserve(cmd.args.size() + 1);
    for (const std::string& arg : cmd.args) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);
    return argv;
}

[[noreturn]] void execCommandOrExit(const SimpleCommand& cmd,
                                    const std::vector<char*>& argv) {
    execvp(argv[0], argv.data());

    const int err = errno;
    if (err == ENOENT) {
        std::cerr << "mini-shell: " << cmd.args[0] << ": command not found\n";
        _exit(127);
    }
    std::cerr << "mini-shell: " << cmd.args[0] << ": "
              << std::strerror(err) << '\n';
    _exit(err == EACCES ? 126 : 127);
}

std::string formatCommandSummary(const SimpleCommand& cmd) {
    std::string summary;
    for (std::size_t i = 0; i < cmd.args.size(); ++i) {
        if (i > 0) {
            summary += ' ';
        }
        summary += cmd.args[i];
    }
    return summary;
}

} // namespace

bool Executor::isShellHandledCommand(const std::string& name) {
    return Builtins::isBuiltin(name) || ProcessManager::isProcessCommand(name);
}

int Executor::runShellHandledCommand(const SimpleCommand& cmd,
                                     BuiltinContext& context,
                                     JobManager& jobManager) {
    if (Builtins::isBuiltin(cmd.args[0])) {
        return Builtins::execute(cmd, context);
    }
    return ProcessManager::executeCommand(cmd, jobManager);
}

bool Executor::applyRedirections(const SimpleCommand& cmd) {
    if (!cmd.inputFile.empty()) {
        if (!redirectFileToFd(cmd.inputFile, O_RDONLY, 0, STDIN_FILENO)) {
            return false;
        }
    }

    if (!cmd.outputFile.empty()) {
        const int flags = O_WRONLY | O_CREAT | (cmd.appendOutput ? O_APPEND : O_TRUNC);
        if (!redirectFileToFd(cmd.outputFile, flags, 0644, STDOUT_FILENO)) {
            return false;
        }
    }

    if (!cmd.errorFile.empty()) {
        const int flags = O_WRONLY | O_CREAT | O_TRUNC;
        if (!redirectFileToFd(cmd.errorFile, flags, 0644, STDERR_FILENO)) {
            return false;
        }
    }

    return true;
}

int Executor::executeInShell(const SimpleCommand& cmd,
                             BuiltinContext& context,
                             JobManager& jobManager) const {
    const bool hasIn = !cmd.inputFile.empty();
    const bool hasOut = !cmd.outputFile.empty();
    const bool hasErr = !cmd.errorFile.empty();

    if (!hasIn && !hasOut && !hasErr) {
        const int status = runShellHandledCommand(cmd, context, jobManager);
        lastExitStatus_ = status;
        context.lastExitStatus = status;
        return status;
    }

    std::cout.flush();
    std::cerr.flush();

    StdFdRestorer restorer(hasIn, hasOut, hasErr);
    if (!restorer.ok()) {
        std::cerr << "mini-shell: failed to save file descriptors: "
                  << std::strerror(errno) << '\n';
        lastExitStatus_ = 1;
        context.lastExitStatus = 1;
        return 1;
    }

    if (!applyRedirections(cmd)) {
        lastExitStatus_ = 1;
        context.lastExitStatus = 1;
        return 1;
    }

    const int status = runShellHandledCommand(cmd, context, jobManager);
    lastExitStatus_ = status;
    context.lastExitStatus = status;
    return status;
}

ExecutionResult Executor::executeSingle(const SimpleCommand& cmd,
                                        bool background,
                                        JobManager* jobManager,
                                        const std::string& rawCommand) const {
    ExecutionResult result;
    result.isBackground = background;

    if (cmd.args.empty()) {
        return result;
    }

    const std::vector<char*> argv = buildArgv(cmd);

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
        SignalHandler::resetForChild();
        if (background) {
            // Isolate background jobs in their own process group so Ctrl+C does not kill them.
            setpgid(0, 0);
        }
        if (!applyRedirections(cmd)) {
            _exit(1);
        }
        execCommandOrExit(cmd, argv);
    }

    if (background) {
        setpgid(pid, pid);
    }

    result.launched = true;
    result.pid = pid;
    result.pids.push_back(pid);

    if (background) {
        if (jobManager != nullptr) {
            const std::string label =
                rawCommand.empty() ? formatCommandSummary(cmd) : rawCommand;
            const int jobId = jobManager->addJob(result.pids, label);
            std::cout << "[" << jobId << "] " << pid << '\n';
        } else {
            std::cout << "[bg] Started PID " << pid
                      << " (PPID " << getpid() << "): " << cmd.args[0] << '\n';
        }
        result.exitStatus = 0;
        return result;
    }

    const int status = waitForChild(pid);
    lastExitStatus_ = status;
    result.exitStatus = status;
    return result;
}

ExecutionResult Executor::executePipeline(const Pipeline& pipeline,
                                          BuiltinContext& context,
                                          JobManager& jobManager,
                                          const std::string& rawCommand) const {
    ExecutionResult result;
    result.isBackground = pipeline.background;

    const std::size_t count = pipeline.commands.size();
    if (count == 0) {
        return result;
    }

    if (count == 1) {
        const SimpleCommand& cmd = pipeline.commands[0];
        if (isShellHandledCommand(cmd.args[0])) {
            if (pipeline.background) {
                std::cerr << "mini-shell: built-in command '" << cmd.args[0]
                          << "' cannot run in background\n";
                lastExitStatus_ = 1;
                context.lastExitStatus = 1;
                result.exitStatus = 1;
                return result;
            }
            result.exitStatus = executeInShell(cmd, context, jobManager);
            return result;
        }
        return executeSingle(cmd, pipeline.background, &jobManager, rawCommand);
    }

    std::cout.flush();
    std::cerr.flush();

    UniqueFd prevReadFd;
    std::vector<pid_t> childPids;
    childPids.reserve(count);
    pid_t bgPgid = 0;

    for (std::size_t i = 0; i < count; ++i) {
        const SimpleCommand& cmd = pipeline.commands[i];
        const bool isLast = (i + 1 == count);

        UniqueFd nextReadFd;
        UniqueFd nextWriteFd;
        if (!isLast) {
            int pipefd[2] = {-1, -1};
            if (pipe(pipefd) < 0) {
                std::cerr << "mini-shell: pipe failed: " << std::strerror(errno) << '\n';
                for (pid_t launchedPid : childPids) {
                    waitForChild(launchedPid, false);
                }
                lastExitStatus_ = 1;
                result.exitStatus = 1;
                return result;
            }
            nextReadFd.reset(pipefd[0]);
            nextWriteFd.reset(pipefd[1]);
        }

        const bool shellHandled = isShellHandledCommand(cmd.args[0]);
        const std::vector<char*> argv = shellHandled ? std::vector<char*>{} : buildArgv(cmd);

        const pid_t pid = fork();
        if (pid < 0) {
            std::cerr << "mini-shell: fork failed in pipeline: "
                      << std::strerror(errno) << '\n';
            prevReadFd.reset();
            nextReadFd.reset();
            nextWriteFd.reset();
            for (pid_t launchedPid : childPids) {
                waitForChild(launchedPid, false);
            }
            lastExitStatus_ = 1;
            result.exitStatus = 1;
            return result;
        }

        if (pid == 0) {
            // --- Child stage i ---
            SignalHandler::resetForChild();
            if (pipeline.background) {
                setpgid(0, bgPgid);
            }

            if (prevReadFd.valid()) {
                if (!dupFdToTarget(prevReadFd.get(), STDIN_FILENO, "pipe stdin")) {
                    _exit(1);
                }
                prevReadFd.reset();
            }

            if (!isLast) {
                nextReadFd.reset();
                if (!dupFdToTarget(nextWriteFd.get(), STDOUT_FILENO, "pipe stdout")) {
                    _exit(1);
                }
                nextWriteFd.reset();
            }

            if (!applyRedirections(cmd)) {
                _exit(1);
            }

            if (shellHandled) {
                const int status = runShellHandledCommand(cmd, context, jobManager);
                std::cout.flush();
                std::cerr.flush();
                _exit(status);
            }

            execCommandOrExit(cmd, argv);
        }

        // --- Parent ---
        if (pipeline.background) {
            if (bgPgid == 0) {
                bgPgid = pid;
            }
            setpgid(pid, bgPgid);
        }
        childPids.push_back(pid);

        prevReadFd.reset();
        nextWriteFd.reset();
        prevReadFd = std::move(nextReadFd);
    }

    result.launched = true;
    result.pids = childPids;
    result.pid = childPids.back();

    if (pipeline.background) {
        const std::string label =
            rawCommand.empty() ? formatCommandSummary(pipeline.commands.front()) : rawCommand;
        const int jobId = jobManager.addJob(childPids, label);
        std::cout << "[" << jobId << "] " << result.pid << '\n';
        result.exitStatus = 0;
        return result;
    }

    int finalStatus = 0;
    for (std::size_t i = 0; i < childPids.size(); ++i) {
        const bool isLastStage = (i + 1 == childPids.size());
        const int stageStatus = waitForChild(childPids[i], isLastStage);
        if (isLastStage) {
            finalStatus = stageStatus;
        }
    }

    lastExitStatus_ = finalStatus;
    result.exitStatus = finalStatus;
    return result;
}

int Executor::executeChain(const std::vector<PipelineEntry>& chain,
                           BuiltinContext& context,
                           JobManager& jobManager,
                           const std::string& rawCommand) const {
    if (chain.empty()) {
        return lastExitStatus_;
    }

    int currentStatus = lastExitStatus_;
    ChainOperator prevOp = ChainOperator::NONE;

    for (std::size_t i = 0; i < chain.size(); ++i) {
        if (context.shouldExit) {
            break;
        }

        const bool shouldRun =
            (prevOp == ChainOperator::NONE) ||
            (prevOp == ChainOperator::AND && currentStatus == 0) ||
            (prevOp == ChainOperator::OR && currentStatus != 0);

        if (shouldRun) {
            const ExecutionResult res =
                executePipeline(chain[i].pipeline, context, jobManager, rawCommand);
            currentStatus = res.exitStatus;
        }

        prevOp = chain[i].nextOp;
    }

    lastExitStatus_ = currentStatus;
    context.lastExitStatus = currentStatus;
    return currentStatus;
}

int Executor::waitForChild(pid_t pid, bool reportSigpipe) {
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
    if (signaled && (reportSigpipe || termSignal != SIGPIPE)) {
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
