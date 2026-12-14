#include "Executor.hpp"
#include "JobManager.hpp"
#include "Parser.hpp"
#include "ProcessManager.hpp"
#include "SignalHandler.hpp"

#include <cassert>
#include <csignal>
#include <iostream>
#include <unistd.h>

namespace {

void testProcInfoSelf() {
    ProcessInfo info;
    const pid_t selfPid = getpid();
    assert(ProcessManager::getProcessInfo(selfPid, info));
    assert(info.pid == selfPid);
    assert(info.ppid == getppid());
    assert(!info.name.empty());
    assert(info.threads >= 1);
    assert(info.rssKb >= 0);
}

void testProcInfoMissing() {
    ProcessInfo info;
    assert(!ProcessManager::getProcessInfo(99999999, info));
}

void testListProcessesContainsSelf() {
    const auto procs = ProcessManager::listProcesses();
    assert(!procs.empty());

    const pid_t selfPid = getpid();
    bool foundSelf = false;
    for (const auto& p : procs) {
        if (p.pid == selfPid) {
            foundSelf = true;
            break;
        }
    }
    assert(foundSelf);
}

void testBackgroundJobWaitAndKill() {
    Executor exec;
    JobManager jobMgr;
    BuiltinContext ctx;

    // 1. Launch background sleep and verify job tracking
    const ParseResult p1 = Parser::parse("sleep 5 &");
    assert(p1.success);
    const ExecutionResult r1 = exec.executePipeline(p1.pipeline, ctx, jobMgr, "sleep 5 &");
    assert(r1.launched);
    assert(r1.pid > 0);
    assert(jobMgr.jobs().size() == 1);
    assert(jobMgr.jobs()[0].jobId == 1);
    assert(jobMgr.jobs()[0].leadPid == r1.pid);

    // Inspect the sleeping child via /proc
    ProcessInfo childInfo;
    assert(ProcessManager::getProcessInfo(r1.pid, childInfo));
    assert(childInfo.ppid == getpid());

    // Kill the background job via ProcessManager::executeCommand("kill <pid>")
    const ParseResult killCmd = Parser::parse("kill " + std::to_string(r1.pid));
    assert(killCmd.success);
    assert(ProcessManager::executeCommand(killCmd.pipeline.commands[0], jobMgr) == 0);

    // Wait for the killed child via "wait <pid>"
    const ParseResult waitCmd = Parser::parse("wait " + std::to_string(r1.pid));
    assert(waitCmd.success);
    const int waitStatus = ProcessManager::executeCommand(waitCmd.pipeline.commands[0], jobMgr);
    assert(waitStatus == 128 + SIGTERM);
    assert(jobMgr.jobs().empty());
}

void testWaitInvalidPid() {
    JobManager jobMgr;
    bool found = false;
    const int status = jobMgr.waitForPid(99999999, found);
    assert(!found);
    assert(status == 127);
}

void testProcessCommandsFormatting() {
    JobManager jobMgr;
    assert(ProcessManager::isProcessCommand("proc"));
    assert(ProcessManager::isProcessCommand("jobs"));
    assert(ProcessManager::isProcessCommand("ps"));
    assert(ProcessManager::isProcessCommand("kill"));
    assert(ProcessManager::isProcessCommand("wait"));
    assert(ProcessManager::isProcessCommand("procinfo"));
    assert(!ProcessManager::isProcessCommand("echo"));

    const ParseResult procInfoSelf = Parser::parse("procinfo " + std::to_string(getpid()));
    assert(ProcessManager::executeCommand(procInfoSelf.pipeline.commands[0], jobMgr) == 0);

    const ParseResult psCmd = Parser::parse("ps");
    assert(ProcessManager::executeCommand(psCmd.pipeline.commands[0], jobMgr) == 0);

    const ParseResult jobsCmd = Parser::parse("jobs");
    assert(ProcessManager::executeCommand(jobsCmd.pipeline.commands[0], jobMgr) == 0);
}

void testSignalHandlersAndFlags() {
    SignalHandler::resetFlags();
    SignalHandler::installShellHandlers();

    assert(!SignalHandler::consumeSigint());
    assert(!SignalHandler::consumeSigchld());
    assert(!SignalHandler::sigtermReceived());

    // Self-send SIGINT; shell handler must record flag without terminating process.
    assert(raise(SIGINT) == 0);
    assert(SignalHandler::consumeSigint());
    assert(!SignalHandler::consumeSigint());

    // Self-send SIGCHLD; handler must record flag safely.
    assert(raise(SIGCHLD) == 0);
    assert(SignalHandler::consumeSigchld());

    // Self-send SIGTERM; handler must record flag without immediate termination.
    assert(raise(SIGTERM) == 0);
    assert(SignalHandler::sigtermReceived());

    SignalHandler::resetFlags();
    SignalHandler::resetForChild();
}

} // namespace

int main() {
    testProcInfoSelf();
    testProcInfoMissing();
    testListProcessesContainsSelf();
    testBackgroundJobWaitAndKill();
    testWaitInvalidPid();
    testProcessCommandsFormatting();
    testSignalHandlersAndFlags();

    std::cout << "All process manager, job, and signal tests passed!\n";
    return 0;
}
