#include "Builtins.hpp"
#include "Executor.hpp"
#include "LineEditor.hpp"
#include "Parser.hpp"

#include <cassert>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <unistd.h>

namespace {

std::string readWholeFile(const std::string& path) {
    std::ifstream in(path);
    assert(in.is_open());
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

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
    JobManager jobMgr;
    const ParseResult parsed = Parser::parse("sleep 0.1 &");
    assert(parsed.success);
    assert(parsed.pipeline.background);

    const ExecutionResult res =
        exec.executeSingle(parsed.pipeline.commands[0], true, &jobMgr, "sleep 0.1 &");
    assert(res.launched);
    assert(res.isBackground);
    assert(res.pid > 0);
    assert(jobMgr.jobs().size() == 1);

    for (int attempt = 0; attempt < 20 && !jobMgr.jobs().empty(); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        jobMgr.reapFinishedJobs(false);
    }
    assert(jobMgr.jobs().empty());
}

void testBuiltinCdAndPwd() {
    const std::string originalDir = Builtins::currentWorkingDirectory();
    assert(!originalDir.empty());

    BuiltinContext ctx;
    assert(Builtins::isBuiltin("cd"));
    assert(Builtins::isBuiltin("pwd"));
    assert(Builtins::isBuiltin("echo"));
    assert(Builtins::isBuiltin("help"));
    assert(Builtins::isBuiltin("exit"));
    assert(Builtins::isBuiltin("clear"));
    assert(Builtins::isBuiltin("history"));
    assert(!Builtins::isBuiltin("ls"));

    const ParseResult cdTmp = Parser::parse("cd /tmp");
    assert(cdTmp.success);
    assert(Builtins::execute(cdTmp.pipeline.commands[0], ctx) == 0);
    assert(Builtins::currentWorkingDirectory() == "/tmp");
    assert(ctx.previousDir == originalDir);

    const ParseResult cdPrev = Parser::parse("cd -");
    assert(cdPrev.success);
    assert(Builtins::execute(cdPrev.pipeline.commands[0], ctx) == 0);
    assert(Builtins::currentWorkingDirectory() == originalDir);

    const ParseResult cdBad = Parser::parse("cd /nonexistent_dir_xyz_999");
    assert(Builtins::execute(cdBad.pipeline.commands[0], ctx) == 1);
    assert(Builtins::currentWorkingDirectory() == originalDir);
}

void testBuiltinExitAndHistory() {
    BuiltinContext ctx;
    ctx.history.push_back("pwd");
    ctx.history.push_back("ls -l");

    const ParseResult hist = Parser::parse("history");
    assert(Builtins::execute(hist.pipeline.commands[0], ctx) == 0);

    const ParseResult histClear = Parser::parse("history clear");
    assert(Builtins::execute(histClear.pipeline.commands[0], ctx) == 0);
    assert(ctx.history.empty());

    const ParseResult exitCmd = Parser::parse("exit 42");
    assert(Builtins::execute(exitCmd.pipeline.commands[0], ctx) == 42);
    assert(ctx.shouldExit);
}

void testRedirections() {
    const std::string outFile = "/tmp/mini_shell_test_out.txt";
    const std::string errFile = "/tmp/mini_shell_test_err.txt";
    std::remove(outFile.c_str());
    std::remove(errFile.c_str());

    Executor exec;

    // 1. Output redirection > (truncate)
    {
        const ParseResult p = Parser::parse("/bin/echo first_line > " + outFile);
        assert(p.success);
        const ExecutionResult res = exec.executeSingle(p.pipeline.commands[0], false);
        assert(res.exitStatus == 0);
        assert(readWholeFile(outFile) == "first_line\n");
    }

    // 2. Output append >>
    {
        const ParseResult p = Parser::parse("/bin/echo second_line >> " + outFile);
        assert(p.success);
        const ExecutionResult res = exec.executeSingle(p.pipeline.commands[0], false);
        assert(res.exitStatus == 0);
        assert(readWholeFile(outFile) == "first_line\nsecond_line\n");
    }

    // 3. Truncate again with >
    {
        const ParseResult p = Parser::parse("/bin/echo overwritten > " + outFile);
        assert(p.success);
        const ExecutionResult res = exec.executeSingle(p.pipeline.commands[0], false);
        assert(res.exitStatus == 0);
        assert(readWholeFile(outFile) == "overwritten\n");
    }

    // 4. Input redirection <
    {
        const std::string copyFile = "/tmp/mini_shell_test_copy.txt";
        std::remove(copyFile.c_str());
        const ParseResult p = Parser::parse("cat < " + outFile + " > " + copyFile);
        assert(p.success);
        const ExecutionResult res = exec.executeSingle(p.pipeline.commands[0], false);
        assert(res.exitStatus == 0);
        assert(readWholeFile(copyFile) == "overwritten\n");
        std::remove(copyFile.c_str());
    }

    // 5. Error redirection 2>
    {
        const ParseResult p = Parser::parse("ls /nonexistent_mini_shell_path_xyz 2> " + errFile);
        assert(p.success);
        const ExecutionResult res = exec.executeSingle(p.pipeline.commands[0], false);
        assert(res.exitStatus != 0);
        const std::string errText = readWholeFile(errFile);
        assert(!errText.empty());
    }

    // 6. Missing input file fails cleanly in child
    {
        const ParseResult p = Parser::parse("cat < /tmp/mini_shell_missing_input_xyz.txt");
        assert(p.success);
        const ExecutionResult res = exec.executeSingle(p.pipeline.commands[0], false);
        assert(res.exitStatus == 1);
    }

    // 7. Builtin with redirection restores parent stdout cleanly
    {
        BuiltinContext ctx;
        JobManager jobMgr;
        const ParseResult p = Parser::parse("echo builtin_redirect > " + outFile);
        assert(p.success);
        assert(exec.executeInShell(p.pipeline.commands[0], ctx, jobMgr) == 0);
        assert(readWholeFile(outFile) == "builtin_redirect\n");
    }

    std::remove(outFile.c_str());
    std::remove(errFile.c_str());
}

void testPipelines() {
    Executor exec;
    BuiltinContext ctx;
    JobManager jobMgr;
    const std::string inFile = "/tmp/mini_shell_pipe_in.txt";
    const std::string outFile = "/tmp/mini_shell_pipe_out.txt";
    std::remove(inFile.c_str());
    std::remove(outFile.c_str());

    {
        std::ofstream out(inFile);
        out << "alpha.cpp\nbeta.txt\ngamma.cpp\ndelta.md\n";
    }

    // 1. Two-stage pipeline with input/output redirection
    {
        const ParseResult p = Parser::parse("cat < " + inFile + " | grep cpp > " + outFile);
        assert(p.success);
        const ExecutionResult res = exec.executePipeline(p.pipeline, ctx, jobMgr);
        assert(res.launched);
        assert(res.pids.size() == 2);
        assert(res.exitStatus == 0);
        assert(readWholeFile(outFile) == "alpha.cpp\ngamma.cpp\n");
    }

    // 2. Three-stage pipeline: cat | grep cpp | wc -l
    {
        const ParseResult p = Parser::parse("cat " + inFile + " | grep cpp | wc -l > " + outFile);
        assert(p.success);
        const ExecutionResult res = exec.executePipeline(p.pipeline, ctx, jobMgr);
        assert(res.launched);
        assert(res.pids.size() == 3);
        assert(res.exitStatus == 0);
        const std::string result = readWholeFile(outFile);
        assert(result.find('2') != std::string::npos);
    }

    // 3. Built-in inside a pipeline (echo | wc -c)
    {
        const ParseResult p = Parser::parse("echo hello | wc -c > " + outFile);
        assert(p.success);
        const ExecutionResult res = exec.executePipeline(p.pipeline, ctx, jobMgr);
        assert(res.launched);
        assert(res.exitStatus == 0);
        const std::string result = readWholeFile(outFile);
        assert(result.find('6') != std::string::npos);
    }

    // 4. Last stage determines pipeline exit status
    {
        const ParseResult p = Parser::parse("echo something | grep no_match_xyz_123");
        assert(p.success);
        const ExecutionResult res = exec.executePipeline(p.pipeline, ctx, jobMgr);
        assert(res.exitStatus == 1);
    }

    std::remove(inFile.c_str());
    std::remove(outFile.c_str());
}

void testChainingExportAndCompletion() {
    Executor exec;
    BuiltinContext ctx;
    JobManager jobMgr;
    const std::string outFile = "/tmp/mini_shell_chain_out.txt";
    std::remove(outFile.c_str());

    // 1. export, $VAR expansion, and unset
    {
        const ParseResult exp = Parser::parse("export MINI_DEMO_KEY=hello_world");
        assert(exp.success);
        assert(exec.executeChain(exp.chain, ctx, jobMgr) == 0);

        const ParseResult echoVar = Parser::parse("echo $MINI_DEMO_KEY > " + outFile);
        assert(echoVar.success);
        assert(exec.executeChain(echoVar.chain, ctx, jobMgr) == 0);
        assert(readWholeFile(outFile) == "hello_world\n");

        const ParseResult un = Parser::parse("unset MINI_DEMO_KEY");
        assert(un.success);
        assert(exec.executeChain(un.chain, ctx, jobMgr) == 0);

        const ParseResult afterUnset = Parser::parse("echo \"$MINI_DEMO_KEY\" > " + outFile);
        assert(afterUnset.success);
        assert(exec.executeChain(afterUnset.chain, ctx, jobMgr) == 0);
        assert(readWholeFile(outFile) == "\n");
    }

    // 2. && and || short-circuit logic
    {
        const ParseResult p1 = Parser::parse("/bin/false && echo wrong > " + outFile + " || echo recovered > " + outFile);
        assert(p1.success);
        assert(exec.executeChain(p1.chain, ctx, jobMgr) == 0);
        assert(readWholeFile(outFile) == "recovered\n");

        const ParseResult p2 = Parser::parse("/bin/true && echo ok > " + outFile + " || echo skipped > " + outFile);
        assert(p2.success);
        assert(exec.executeChain(p2.chain, ctx, jobMgr) == 0);
        assert(readWholeFile(outFile) == "ok\n");
    }

    // 3. Tab completion helper
    {
        const auto matches = LineEditor::completeToken("procin", true);
        assert(matches.size() == 1);
        assert(matches[0] == "procinfo");

        const std::string lcp = LineEditor::longestCommonPrefix({"proc", "procinfo"});
        assert(lcp == "proc");
    }

    std::remove(outFile.c_str());
}

} // namespace

int main() {
    testForegroundSuccess();
    testForegroundFailureExitCode();
    testInvalidCommand();
    testBackgroundExecutionAndReaping();
    testBuiltinCdAndPwd();
    testBuiltinExitAndHistory();
    testRedirections();
    testPipelines();
    testChainingExportAndCompletion();

    std::cout << "All execution, builtin, redirection, pipeline, and chaining tests passed!\n";
    return 0;
}
