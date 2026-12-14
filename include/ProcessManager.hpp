#ifndef PROCESS_MANAGER_HPP
#define PROCESS_MANAGER_HPP

#include "JobManager.hpp"
#include "Parser.hpp"

#include <string>
#include <sys/types.h>
#include <vector>

/**
 * @brief Snapshot of a Linux process parsed from /proc/<pid>.
 */
struct ProcessInfo {
    pid_t pid = 0;
    pid_t ppid = 0;
    std::string name;
    char stateCode = '?';
    std::string stateDescription;
    std::string commandLine;
    double cpuSeconds = 0.0;
    long rssKb = 0;
    long vmSizeKb = 0;
    int threads = 1;
};

/**
 * @brief Built-in Linux Process Manager backed by /proc and POSIX APIs.
 */
class ProcessManager {
public:
    /**
     * @brief Returns true if cmdName is one of the process management commands
     *        (proc, jobs, ps, kill, wait, procinfo).
     */
    static bool isProcessCommand(const std::string& cmdName);

    /**
     * @brief Executes a process management command and returns an exit status code.
     */
    static int executeCommand(const SimpleCommand& cmd, JobManager& jobManager);

    /**
     * @brief Enumerates active processes from /proc.
     */
    static std::vector<ProcessInfo> listProcesses();

    /**
     * @brief Reads detailed information for a specific PID from /proc/<pid>.
     * @return true if the process exists and was readable, false otherwise.
     */
    static bool getProcessInfo(pid_t pid, ProcessInfo& outInfo);

    /**
     * @brief Sends a POSIX signal (default SIGTERM) to targetPid.
     */
    static int killProcess(pid_t pid, int sig);

    /**
     * @brief Maps single-character /proc state codes ('R', 'S', 'Z', ...) to words.
     */
    static std::string describeState(char stateCode);

private:
    static int handleProc(const std::vector<std::string>& args);
    static int handlePs(const std::vector<std::string>& args);
    static int handleJobs(const std::vector<std::string>& args, JobManager& jobManager);
    static int handleKill(const std::vector<std::string>& args, const JobManager& jobManager);
    static int handleWait(const std::vector<std::string>& args, JobManager& jobManager);
    static int handleProcInfo(const std::vector<std::string>& args);
};

#endif // PROCESS_MANAGER_HPP
