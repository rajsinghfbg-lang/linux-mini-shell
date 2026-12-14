#include "JobManager.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <iostream>
#include <sys/wait.h>

int JobManager::addJob(const std::vector<pid_t>& pids, const std::string& commandLine) {
    if (pids.empty()) {
        return -1;
    }

    Job job;
    job.jobId = nextJobId_++;
    job.leadPid = pids.back();
    job.pids = pids;
    job.pidFinished.assign(pids.size(), false);
    job.commandLine = commandLine;
    job.state = JobState::RUNNING;

    jobs_.push_back(job);
    return job.jobId;
}

void JobManager::reapFinishedJobs(bool printNotifications) {
    int rawStatus = 0;
    pid_t pid = 0;

    while ((pid = waitpid(-1, &rawStatus, WNOHANG | WUNTRACED | WCONTINUED)) > 0) {
        applyWaitEvent(pid, rawStatus, printNotifications);
    }

    if (pid < 0 && errno != ECHILD) {
        std::cerr << "mini-shell: waitpid(WNOHANG) error: "
                  << std::strerror(errno) << '\n';
    }

    cleanupFinishedJobs();
}

int JobManager::waitForPid(pid_t pid, bool& outFound) {
    outFound = false;

    // Drain any pending wait events without deleting completed jobs yet,
    // so we can still return the exit status if pid just finished.
    int pendingStatus = 0;
    pid_t reapedPid = 0;
    while ((reapedPid = waitpid(-1, &pendingStatus, WNOHANG | WUNTRACED | WCONTINUED)) > 0) {
        applyWaitEvent(reapedPid, pendingStatus, false);
    }

    for (const Job& job : jobs_) {
        if (std::find(job.pids.begin(), job.pids.end(), pid) != job.pids.end()) {
            outFound = true;
            if (job.state == JobState::DONE || job.state == JobState::TERMINATED) {
                const int finishedStatus = job.lastExitStatus;
                cleanupFinishedJobs();
                return finishedStatus;
            }
            break;
        }
    }

    int rawStatus = 0;
    while (waitpid(pid, &rawStatus, 0) < 0) {
        if (errno == EINTR) {
            continue;
        }
        if (errno == ECHILD) {
            cleanupFinishedJobs();
            if (!outFound) {
                std::cerr << "mini-shell: wait: pid " << pid
                          << " is not a child of this shell\n";
                return 127;
            }
            return 0;
        }
        std::cerr << "mini-shell: waitpid failed: " << std::strerror(errno) << '\n';
        cleanupFinishedJobs();
        return 1;
    }

    outFound = true;
    applyWaitEvent(pid, rawStatus, false);

    int exitCode = 0;
    if (WIFEXITED(rawStatus)) {
        exitCode = WEXITSTATUS(rawStatus);
    } else if (WIFSIGNALED(rawStatus)) {
        exitCode = 128 + WTERMSIG(rawStatus);
    }

    cleanupFinishedJobs();
    return exitCode;
}

const Job* JobManager::findJobById(int jobId) const {
    for (const Job& job : jobs_) {
        if (job.jobId == jobId) {
            return &job;
        }
    }
    return nullptr;
}

void JobManager::printJobs() const {
    if (jobs_.empty()) {
        std::cout << "No active background jobs.\n";
        return;
    }

    for (const Job& job : jobs_) {
        std::cout << "[" << job.jobId << "] "
                  << stateToString(job.state) << " "
                  << job.commandLine
                  << " (PID " << job.leadPid << ")\n";
    }
}

std::string JobManager::stateToString(JobState state) {
    switch (state) {
        case JobState::RUNNING:    return "Running";
        case JobState::STOPPED:    return "Stopped";
        case JobState::DONE:       return "Done";
        case JobState::TERMINATED: return "Terminated";
    }
    return "Unknown";
}

void JobManager::applyWaitEvent(pid_t pid, int rawStatus, bool printNotifications) {
    for (Job& job : jobs_) {
        for (std::size_t i = 0; i < job.pids.size(); ++i) {
            if (job.pids[i] != pid) {
                continue;
            }

            if (WIFSTOPPED(rawStatus)) {
                job.state = JobState::STOPPED;
                if (printNotifications) {
                    std::cout << "[" << job.jobId << "] Stopped "
                              << job.commandLine << " (PID " << pid << ")\n";
                }
                return;
            }

            if (WIFCONTINUED(rawStatus)) {
                job.state = JobState::RUNNING;
                return;
            }

            job.pidFinished[i] = true;
            const bool isLead = (i + 1 == job.pids.size());
            if (WIFEXITED(rawStatus) && isLead) {
                job.lastExitStatus = WEXITSTATUS(rawStatus);
            } else if (WIFSIGNALED(rawStatus) && isLead) {
                job.termSignal = WTERMSIG(rawStatus);
                job.lastExitStatus = 128 + job.termSignal;
            }

            const bool allDone = std::all_of(
                job.pidFinished.begin(),
                job.pidFinished.end(),
                [](bool finished) { return finished; });

            if (allDone) {
                if (job.termSignal != 0) {
                    job.state = JobState::TERMINATED;
                    if (printNotifications) {
                        std::cout << "[" << job.jobId << "] Terminated (signal "
                                  << job.termSignal << ") " << job.commandLine
                                  << " (PID " << job.leadPid << ")\n";
                    }
                } else {
                    job.state = JobState::DONE;
                    if (printNotifications) {
                        std::cout << "[" << job.jobId << "] Done (exit "
                                  << job.lastExitStatus << ") " << job.commandLine
                                  << " (PID " << job.leadPid << ")\n";
                    }
                }
            }
            return;
        }
    }

    // Untracked child process finished (e.g., internal test or stray child).
    if (printNotifications && (WIFEXITED(rawStatus) || WIFSIGNALED(rawStatus))) {
        if (WIFSIGNALED(rawStatus)) {
            std::cout << "[bg] PID " << pid
                      << " terminated by signal " << WTERMSIG(rawStatus) << '\n';
        } else {
            std::cout << "[bg] PID " << pid
                      << " finished (exit status " << WEXITSTATUS(rawStatus) << ")\n";
        }
    }
}

void JobManager::cleanupFinishedJobs() {
    jobs_.erase(
        std::remove_if(jobs_.begin(), jobs_.end(), [](const Job& job) {
            return job.state == JobState::DONE || job.state == JobState::TERMINATED;
        }),
        jobs_.end());

    if (jobs_.empty()) {
        nextJobId_ = 1;
    }
}
