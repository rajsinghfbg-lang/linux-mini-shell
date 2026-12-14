#include "Parser.hpp"

#include <cassert>
#include <cstdlib>
#include <iostream>

namespace {

void testSimpleCommand() {
    const ParseResult res = Parser::parse("  ls   -la   /tmp ");
    assert(res.success);
    assert(!res.pipeline.background);
    assert(res.pipeline.commands.size() == 1);
    assert(res.pipeline.commands[0].args.size() == 3);
    assert(res.pipeline.commands[0].args[0] == "ls");
    assert(res.pipeline.commands[0].args[1] == "-la");
    assert(res.pipeline.commands[0].args[2] == "/tmp");
}

void testQuotesAndEscapes() {
    const ParseResult res = Parser::parse(
        R"(echo "hello   world" 'single | > &' "" foo\ bar "a\"b")");
    assert(res.success);
    assert(res.pipeline.commands.size() == 1);
    const auto& args = res.pipeline.commands[0].args;
    assert(args.size() == 6);
    assert(args[0] == "echo");
    assert(args[1] == "hello   world");
    assert(args[2] == "single | > &");
    assert(args[3] == "");
    assert(args[4] == "foo bar");
    assert(args[5] == "a\"b");
}

void testRedirectionsAndNoSpaces() {
    const ParseResult res = Parser::parse("grep error<input.log>>out.txt 2>err.txt");
    assert(res.success);
    assert(res.pipeline.commands.size() == 1);
    const auto& cmd = res.pipeline.commands[0];
    assert(cmd.args.size() == 2);
    assert(cmd.args[0] == "grep");
    assert(cmd.args[1] == "error");
    assert(cmd.inputFile == "input.log");
    assert(cmd.outputFile == "out.txt");
    assert(cmd.appendOutput == true);
    assert(cmd.errorFile == "err.txt");
}

void testFilenameWithTwoBeforeRedirect() {
    const ParseResult res = Parser::parse("cat file2>out.txt");
    assert(res.success);
    const auto& cmd = res.pipeline.commands[0];
    assert(cmd.args.size() == 2);
    assert(cmd.args[0] == "cat");
    assert(cmd.args[1] == "file2");
    assert(cmd.outputFile == "out.txt");
    assert(cmd.errorFile.empty());
}

void testPipelineAndBackground() {
    const ParseResult res = Parser::parse("ls -l | grep cpp | wc -l &");
    assert(res.success);
    assert(res.pipeline.background);
    assert(res.pipeline.commands.size() == 3);
    assert(res.pipeline.commands[0].args == (std::vector<std::string>{"ls", "-l"}));
    assert(res.pipeline.commands[1].args == (std::vector<std::string>{"grep", "cpp"}));
    assert(res.pipeline.commands[2].args == (std::vector<std::string>{"wc", "-l"}));
}

void testWhitespaceOnly() {
    const ParseResult res = Parser::parse("   \t   ");
    assert(res.success);
    assert(res.pipeline.commands.empty());
}

void testSyntaxErrors() {
    assert(!Parser::parse("echo \"unclosed").success);
    assert(!Parser::parse("echo 'unclosed").success);
    assert(!Parser::parse("echo trailing\\").success);
    assert(!Parser::parse("| ls").success);
    assert(!Parser::parse("ls |").success);
    assert(!Parser::parse("ls | | wc").success);
    assert(!Parser::parse("ls >").success);
    assert(!Parser::parse("ls > | wc").success);
    assert(!Parser::parse("> only_redirect.txt").success);
    assert(!Parser::parse("sleep 5 & ls").success);
    assert(!Parser::parse("&").success);
}

void testCommandChainingAndVariables() {
    setenv("MINI_SHELL_TEST_VAR", "linux_os", 1);

    // Variable expansion respects single vs double quotes and $?
    const ParseResult vars = Parser::parse(
        R"(echo $MINI_SHELL_TEST_VAR "${MINI_SHELL_TEST_VAR}_2" '$MINI_SHELL_TEST_VAR' \$MINI_SHELL_TEST_VAR $?)",
        42);
    assert(vars.success);
    assert(vars.pipeline.commands.size() == 1);
    const auto& args = vars.pipeline.commands[0].args;
    assert(args.size() == 6);
    assert(args[1] == "linux_os");
    assert(args[2] == "linux_os_2");
    assert(args[3] == "$MINI_SHELL_TEST_VAR");
    assert(args[4] == "$MINI_SHELL_TEST_VAR");
    assert(args[5] == "42");

    unsetenv("MINI_SHELL_TEST_VAR");

    // Chained pipelines with && and ||
    const ParseResult chainRes = Parser::parse("ls | grep cpp && echo ok || echo fail");
    assert(chainRes.success);
    assert(chainRes.chain.size() == 3);
    assert(chainRes.chain[0].pipeline.commands.size() == 2);
    assert(chainRes.chain[0].nextOp == ChainOperator::AND);
    assert(chainRes.chain[1].nextOp == ChainOperator::OR);
    assert(chainRes.chain[2].nextOp == ChainOperator::NONE);

    // Invalid chain syntax
    assert(!Parser::parse("&& ls").success);
    assert(!Parser::parse("|| ls").success);
    assert(!Parser::parse("ls &&").success);
    assert(!Parser::parse("ls ||").success);
    assert(!Parser::parse("ls && || pwd").success);
}

} // namespace

int main() {
    testSimpleCommand();
    testQuotesAndEscapes();
    testRedirectionsAndNoSpaces();
    testFilenameWithTwoBeforeRedirect();
    testPipelineAndBackground();
    testWhitespaceOnly();
    testSyntaxErrors();
    testCommandChainingAndVariables();

    std::cout << "All parser tests passed!\n";
    return 0;
}
