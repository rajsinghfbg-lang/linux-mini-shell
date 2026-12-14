#ifndef JOB_MANAGER_HPP
#define JOB_MANAGER_HPP

#include <string>
#include <sys/types.h>
#include <vector>

/**
 * @brief Execution state of a tracked background job.
 */
enum class JobState {
    RUNNING,
    STOPPED,
    DONE,
    TERMINATED
};

/**
 * @brief Represents one foreground/background job (single command or pipeline).
 */
struct Job {
    int jobId = 0;
    pid_t leadPid = -1;
    std::vector<pid_t> pids;
    std::vector<bool> pidFinished;
    std::string commandLine;
    JobState state = JobState::RUNNING;
    int lastExitStatus = 0;
    int termSignal = 0;
};

/**
 * @brief Tracks background jobs, reaps finished children, and implements jobs/wait.
 */
class JobManager {
public:
    JobManager() = default;
    ~JobManager() = default;

    /**
     * @brief Registers a new background job and returns its assigned job ID.
     */
    int addJob(const std::vector<pid_t>& pids, const std::string& commandLine);

    /**
     * @brief Non-blockingly reaps any finished/stopped children and updates jobs.
     * @param printNotifications If true, prints job completion messages to stdout.
     */
    void reapFinishedJobs(bool printNotifications = true);

    /**
     * @brief Waits for a specific PID (or %jobId) and returns its exit status.
     */
    int waitForPid(pid_t pid, bool& outFound);

    /**
     * @brief Finds a job by its 1-based job ID. Returns nullptr if not found.
     */
    const Job* findJobById(int jobId) const;

    /**
     * @brief Returns all currently tracked active jobs.
     */
    const std::vector<Job>& jobs() const { return jobs_; }

    /**
     * @brief Prints all background jobs in a clean formatted table.
     */
    void printJobs() const;

    /**
     * @brief Converts a JobState enum to a human-readable string.
     */
    static std::string stateToString(JobState state);

private:
    std::vector<Job> jobs_;
    int nextJobId_ = 1;

    void applyWaitEvent(pid_t pid, int rawStatus, bool printNotifications);
    void cleanupFinishedJobs();
};

#endif // JOB_MANAGER_HPP
