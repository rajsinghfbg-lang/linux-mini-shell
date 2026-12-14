#include "Executor.hpp"
#include "Parser.hpp"

#include <cassert>
#include <iostream>
#include <thread>
#include <chrono>

namespace {

void testForegroundSuccess() {
    Executor exec;
    const ParseResult parsed = Parser::parse("/bin/true");
    assert(parsed.success);
    const ExecutionResult res = exec.executeSingle(parsed.pipeline.commands[0], false);
    assert(res.launched);
    assert(!res.isBackground);
    assert(res.pid > 0);
    assert(res.exitStatus == 0);
    assert(exec.lastExitStatus() == 0);
}

void testForegroundFailureExitCode() {
    Executor exec;
    const ParseResult parsed = Parser::parse("/bin/false");
    assert(parsed.success);
    const ExecutionResult res = exec.executeSingle(parsed.pipeline.commands[0], false);
    assert(res.launched);
    assert(res.exitStatus == 1);
    assert(exec.lastExitStatus() == 1);
}

void testInvalidCommand() {
    Executor exec;
    const ParseResult parsed = Parser::parse("nonexistent_command_xyz_98765");
    assert(parsed.success);
    const ExecutionResult res = exec.executeSingle(parsed.pipeline.commands[0], false);
    assert(res.launched);
    assert(res.exitStatus == 127);
    assert(exec.lastExitStatus() == 127);
}

void testBackgroundExecutionAndReaping() {
    Executor exec;
    const ParseResult parsed = Parser::parse("sleep 0.1 &");
    assert(parsed.success);
    assert(parsed.pipeline.background);

    const ExecutionResult res = exec.executeSingle(parsed.pipeline.commands[0], true);
    assert(res.launched);
    assert(res.isBackground);
    assert(res.pid > 0);

    // Wait slightly longer than 0.1s so the child exits and becomes reapable.
    bool reapedTarget = false;
    for (int attempt = 0; attempt < 20 && !reapedTarget; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        const auto reaped = exec.reapFinishedChildren();
        for (const auto& proc : reaped) {
            if (proc.pid == res.pid) {
                assert(!proc.signaled);
                assert(proc.exitStatus == 0);
                reapedTarget = true;
            }
        }
    }
    assert(reapedTarget);
}

} // namespace

int main() {
    testForegroundSuccess();
    testForegroundFailureExitCode();
    testInvalidCommand();
    testBackgroundExecutionAndReaping();

    std::cout << "All execution tests passed!\n";
    return 0;
}
