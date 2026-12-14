#include "ProcessManager.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <unistd.h>

namespace {

/**
 * @brief RAII wrapper for POSIX DIR* opened by opendir().
 */
class UniqueDir {
public:
    explicit UniqueDir(DIR* dir = nullptr) : dir_(dir) {}
    ~UniqueDir() {
        if (dir_ != nullptr) {
            closedir(dir_);
        }
    }

    UniqueDir(const UniqueDir&) = delete;
    UniqueDir& operator=(const UniqueDir&) = delete;

    DIR* get() const { return dir_; }
    bool valid() const { return dir_ != nullptr; }

private:
    DIR* dir_;
};

bool isAllDigits(const char* text) {
    if (text == nullptr || *text == '\0') {
        return false;
    }
    for (const char* p = text; *p != '\0'; ++p) {
        if (!std::isdigit(static_cast<unsigned char>(*p))) {
            return false;
        }
    }
    return true;
}

bool parseLongStrict(const std::string& text, long& outVal) {
    if (text.empty()) {
        return false;
    }
    errno = 0;
    char* endPtr = nullptr;
    const long val = std::strtol(text.c_str(), &endPtr, 10);
    if (errno == ERANGE || endPtr == text.c_str() || *endPtr != '\0') {
        return false;
    }
    outVal = val;
    return true;
}

int parseSignalSpec(const std::string& spec) {
    std::string s = spec;
    if (!s.empty() && s[0] == '-') {
        s = s.substr(1);
    }
    if (s.empty()) {
        return -1;
    }

    long sigNum = 0;
    if (parseLongStrict(s, sigNum)) {
        return (sigNum > 0 && sigNum < 64) ? static_cast<int>(sigNum) : -1;
    }

    // Upper-case common signal names (with or without SIG prefix).
    for (char& ch : s) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    if (s.rfind("SIG", 0) == 0) {
        s = s.substr(3);
    }

    if (s == "HUP")  return SIGHUP;
    if (s == "INT")  return SIGINT;
    if (s == "QUIT") return SIGQUIT;
    if (s == "KILL") return SIGKILL;
    if (s == "TERM") return SIGTERM;
    if (s == "STOP") return SIGSTOP;
    if (s == "CONT") return SIGCONT;
    if (s == "USR1") return SIGUSR1;
    if (s == "USR2") return SIGUSR2;

    return -1;
}

std::string readProcCmdline(pid_t pid, const std::string& fallbackName) {
    const std::string path = "/proc/" + std::to_string(pid) + "/cmdline";
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return "[" + fallbackName + "]";
    }

    std::ostringstream buffer;
    buffer << in.rdbuf();
    std::string raw = buffer.str();
    if (raw.empty()) {
        return "[" + fallbackName + "]";
    }

    for (char& ch : raw) {
        if (ch == '\0') {
            ch = ' ';
        }
    }
    while (!raw.empty() && raw.back() == ' ') {
        raw.pop_back();
    }
    return raw.empty() ? ("[" + fallbackName + "]") : raw;
}

void readProcStatusMemory(pid_t pid, ProcessInfo& info) {
    const std::string path = "/proc/" + std::to_string(pid) + "/status";
    std::ifstream in(path);
    if (!in.is_open()) {
        return;
    }

    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("VmRSS:", 0) == 0) {
            std::istringstream iss(line.substr(6));
            long kb = 0;
            if (iss >> kb) {
                info.rssKb = kb;
            }
        } else if (line.rfind("VmSize:", 0) == 0) {
            std::istringstream iss(line.substr(7));
            long kb = 0;
            if (iss >> kb) {
                info.vmSizeKb = kb;
            }
        } else if (line.rfind("Threads:", 0) == 0) {
            std::istringstream iss(line.substr(8));
            int count = 0;
            if (iss >> count) {
                info.threads = count;
            }
        }
    }
}

void printProcessTable(const std::vector<ProcessInfo>& procs) {
    std::cout << std::left
              << std::setw(8) << "PID"
              << std::setw(8) << "PPID"
              << std::setw(14) << "STATE"
              << std::setw(10) << "CPU(s)"
              << std::setw(11) << "MEM(KB)"
              << std::setw(20) << "NAME"
              << "COMMAND\n";

    std::cout << std::string(86, '-') << '\n';

    for (const ProcessInfo& p : procs) {
        std::string shortName = p.name;
        if (shortName.size() > 18) {
            shortName = shortName.substr(0, 15) + "...";
        }

        std::string shortCmd = p.commandLine;
        if (shortCmd.size() > 50) {
            shortCmd = shortCmd.substr(0, 47) + "...";
        }

        std::ostringstream cpuStr;
        cpuStr << std::fixed << std::setprecision(2) << p.cpuSeconds;

        const std::string stateLabel =
            std::string(1, p.stateCode) + " (" + p.stateDescription + ")";

        std::cout << std::left
                  << std::setw(8) << p.pid
                  << std::setw(8) << p.ppid
                  << std::setw(14) << stateLabel
                  << std::setw(10) << cpuStr.str()
                  << std::setw(11) << p.rssKb
                  << std::setw(20) << shortName
                  << shortCmd << '\n';
    }
}

} // namespace

bool ProcessManager::isProcessCommand(const std::string& cmdName) {
    return cmdName == "proc" ||
           cmdName == "jobs" ||
           cmdName == "ps" ||
           cmdName == "kill" ||
           cmdName == "wait" ||
           cmdName == "procinfo";
}

int ProcessManager::executeCommand(const SimpleCommand& cmd, JobManager& jobManager) {
    if (cmd.args.empty()) {
        return 0;
    }

    const std::string& name = cmd.args[0];
    if (name == "proc") {
        return handleProc(cmd.args);
    }
    if (name == "ps") {
        return handlePs(cmd.args);
    }
    if (name == "jobs") {
        return handleJobs(cmd.args, jobManager);
    }
    if (name == "kill") {
        return handleKill(cmd.args, jobManager);
    }
    if (name == "wait") {
        return handleWait(cmd.args, jobManager);
    }
    if (name == "procinfo") {
        return handleProcInfo(cmd.args);
    }
    return 127;
}

std::string ProcessManager::describeState(char stateCode) {
    switch (stateCode) {
        case 'R': return "Running";
        case 'S': return "Sleeping";
        case 'D': return "DiskSleep";
        case 'Z': return "Zombie";
        case 'T': return "Stopped";
        case 't': return "Traced";
        case 'I': return "Idle";
        case 'X': return "Dead";
        default:  return "Unknown";
    }
}

bool ProcessManager::getProcessInfo(pid_t pid, ProcessInfo& outInfo) {
    const std::string statPath = "/proc/" + std::to_string(pid) + "/stat";
    std::ifstream in(statPath);
    if (!in.is_open()) {
        return false;
    }

    std::string statLine;
    if (!std::getline(in, statLine)) {
        return false;
    }

    // Comm field is enclosed in '(' and ')' and may itself contain spaces or parens.
    const std::size_t openParen = statLine.find('(');
    const std::size_t closeParen = statLine.rfind(')');
    if (openParen == std::string::npos || closeParen == std::string::npos ||
        closeParen <= openParen) {
        return false;
    }

    outInfo = ProcessInfo{};
    outInfo.pid = pid;
    outInfo.name = statLine.substr(openParen + 1, closeParen - openParen - 1);

    std::istringstream rest(statLine.substr(closeParen + 1));
    std::vector<std::string> fields;
    std::string token;
    while (rest >> token) {
        fields.push_back(token);
    }

    // After "(comm)":
    // [0]=state(3), [1]=ppid(4), [11]=utime(14), [12]=stime(15), [17]=threads(20),
    // [20]=vsize(23), [21]=rss(24)
    if (fields.size() < 22) {
        return false;
    }

    outInfo.stateCode = fields[0].empty() ? '?' : fields[0][0];
    outInfo.stateDescription = describeState(outInfo.stateCode);

    long parsedVal = 0;
    if (parseLongStrict(fields[1], parsedVal)) {
        outInfo.ppid = static_cast<pid_t>(parsedVal);
    }

    unsigned long long utime = 0;
    unsigned long long stime = 0;
    try {
        utime = std::stoull(fields[11]);
        stime = std::stoull(fields[12]);
    } catch (...) {
        utime = 0;
        stime = 0;
    }

    const long clkTck = sysconf(_SC_CLK_TCK);
    if (clkTck > 0) {
        outInfo.cpuSeconds = static_cast<double>(utime + stime) / static_cast<double>(clkTck);
    }

    if (parseLongStrict(fields[17], parsedVal)) {
        outInfo.threads = static_cast<int>(parsedVal);
    }

    try {
        const unsigned long long vsizeBytes = std::stoull(fields[20]);
        outInfo.vmSizeKb = static_cast<long>(vsizeBytes / 1024ULL);
    } catch (...) {
        outInfo.vmSizeKb = 0;
    }

    long rssPages = 0;
    if (parseLongStrict(fields[21], rssPages)) {
        const long pageSize = sysconf(_SC_PAGESIZE);
        if (pageSize > 0) {
            outInfo.rssKb = (rssPages * pageSize) / 1024L;
        }
    }

    // Supplement with /proc/<pid>/status and /proc/<pid>/cmdline.
    readProcStatusMemory(pid, outInfo);
    outInfo.commandLine = readProcCmdline(pid, outInfo.name);
    return true;
}

std::vector<ProcessInfo> ProcessManager::listProcesses() {
    std::vector<ProcessInfo> processes;
    UniqueDir procDir(opendir("/proc"));
    if (!procDir.valid()) {
        std::cerr << "mini-shell: failed to open /proc: "
                  << std::strerror(errno) << '\n';
        return processes;
    }

    while (const dirent* entry = readdir(procDir.get())) {
        if (!isAllDigits(entry->d_name)) {
            continue;
        }

        long pidVal = 0;
        if (!parseLongStrict(entry->d_name, pidVal) || pidVal <= 0) {
            continue;
        }

        ProcessInfo info;
        if (getProcessInfo(static_cast<pid_t>(pidVal), info)) {
            processes.push_back(std::move(info));
        }
    }

    std::sort(processes.begin(), processes.end(),
              [](const ProcessInfo& a, const ProcessInfo& b) {
                  return a.pid < b.pid;
              });

    return processes;
}

int ProcessManager::killProcess(pid_t pid, int sig) {
    if (::kill(pid, sig) != 0) {
        std::cerr << "mini-shell: kill(" << pid << "): "
                  << std::strerror(errno) << '\n';
        return 1;
    }
    return 0;
}

int ProcessManager::handleProc(const std::vector<std::string>& args) {
    if (args.size() > 1) {
        std::cerr << "mini-shell: proc: unexpected argument '" << args[1] << "'\n";
        return 1;
    }

    const auto allProcs = listProcesses();
    printProcessTable(allProcs);
    std::cout << "Total active processes: " << allProcs.size() << '\n';
    return 0;
}

int ProcessManager::handlePs(const std::vector<std::string>& args) {
    // Support both 'ps' and 'ps aux' / 'ps -ef' style flags cleanly.
    const auto allProcs = listProcesses();
    const bool showAll = (args.size() > 1);

    if (showAll) {
        printProcessTable(allProcs);
        return 0;
    }

    // By default 'ps' filters to processes sharing this shell's process family
    // or active user-space processes tied to the current shell session.
    const pid_t shellPid = getpid();
    const pid_t shellParentPid = getppid();
    std::vector<ProcessInfo> filtered;
    for (const ProcessInfo& p : allProcs) {
        if (p.pid == shellPid || p.ppid == shellPid || p.pid == shellParentPid) {
            filtered.push_back(p);
        }
    }

    if (filtered.empty()) {
        printProcessTable(allProcs);
    } else {
        printProcessTable(filtered);
    }
    return 0;
}

int ProcessManager::handleJobs(const std::vector<std::string>& args,
                               JobManager& jobManager) {
    if (args.size() > 1) {
        std::cerr << "mini-shell: jobs: too many arguments\n";
        return 1;
    }
    jobManager.reapFinishedJobs(true);
    jobManager.printJobs();
    return 0;
}

int ProcessManager::handleKill(const std::vector<std::string>& args,
                               const JobManager& jobManager) {
    if (args.size() < 2 || args.size() > 3) {
        std::cerr << "Usage: kill [-SIGNAL] <PID | %jobID>\n";
        return 1;
    }

    int sig = SIGTERM;
    std::string targetArg = args[1];

    if (args.size() == 3) {
        sig = parseSignalSpec(args[1]);
        if (sig < 0) {
            std::cerr << "mini-shell: kill: invalid signal '" << args[1] << "'\n";
            return 1;
        }
        targetArg = args[2];
    }

    if (!targetArg.empty() && targetArg[0] == '%') {
        long jobId = 0;
        if (!parseLongStrict(targetArg.substr(1), jobId) || jobId <= 0) {
            std::cerr << "mini-shell: kill: invalid job ID '" << targetArg << "'\n";
            return 1;
        }
        const Job* job = jobManager.findJobById(static_cast<int>(jobId));
        if (job == nullptr) {
            std::cerr << "mini-shell: kill: %" << jobId << ": no such job\n";
            return 1;
        }
        int status = 0;
        for (pid_t pid : job->pids) {
            if (killProcess(pid, sig) != 0) {
                status = 1;
            }
        }
        return status;
    }

    long pidVal = 0;
    if (!parseLongStrict(targetArg, pidVal) || pidVal <= 0) {
        std::cerr << "mini-shell: kill: invalid PID '" << targetArg << "'\n";
        return 1;
    }

    return killProcess(static_cast<pid_t>(pidVal), sig);
}

int ProcessManager::handleWait(const std::vector<std::string>& args,
                               JobManager& jobManager) {
    if (args.size() != 2) {
        std::cerr << "Usage: wait <PID | %jobID>\n";
        return 1;
    }

    pid_t targetPid = -1;
    if (!args[1].empty() && args[1][0] == '%') {
        long jobId = 0;
        if (!parseLongStrict(args[1].substr(1), jobId) || jobId <= 0) {
            std::cerr << "mini-shell: wait: invalid job ID '" << args[1] << "'\n";
            return 1;
        }
        const Job* job = jobManager.findJobById(static_cast<int>(jobId));
        if (job == nullptr) {
            std::cerr << "mini-shell: wait: %" << jobId << ": no such job\n";
            return 127;
        }
        targetPid = job->leadPid;
    } else {
        long pidVal = 0;
        if (!parseLongStrict(args[1], pidVal) || pidVal <= 0) {
            std::cerr << "mini-shell: wait: invalid PID '" << args[1] << "'\n";
            return 1;
        }
        targetPid = static_cast<pid_t>(pidVal);
    }

    bool found = false;
    return jobManager.waitForPid(targetPid, found);
}

int ProcessManager::handleProcInfo(const std::vector<std::string>& args) {
    if (args.size() != 2) {
        std::cerr << "Usage: procinfo <PID>\n";
        return 1;
    }

    long pidVal = 0;
    if (!parseLongStrict(args[1], pidVal) || pidVal <= 0) {
        std::cerr << "mini-shell: procinfo: invalid PID '" << args[1] << "'\n";
        return 1;
    }

    ProcessInfo info;
    if (!getProcessInfo(static_cast<pid_t>(pidVal), info)) {
        std::cerr << "mini-shell: procinfo: process " << pidVal
                  << " not found or unreadable\n";
        return 1;
    }

    std::cout << "PID: " << info.pid << '\n'
              << "PPID: " << info.ppid << '\n'
              << "NAME: " << info.name << '\n'
              << "STATE: " << info.stateDescription << " (" << info.stateCode << ")\n"
              << "COMMAND: " << info.commandLine << '\n'
              << "THREADS: " << info.threads << '\n'
              << "CPU_TIME: " << std::fixed << std::setprecision(2)
              << info.cpuSeconds << "s\n"
              << "MEMORY_RSS: " << info.rssKb << " KB\n"
              << "MEMORY_VSZ: " << info.vmSizeKb << " KB\n";
    return 0;
}
