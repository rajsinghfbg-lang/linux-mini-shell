#include "Shell.hpp"
#include "Parser.hpp"

#include <iostream>
#include <unistd.h>

Shell::Shell()
    : running_(true),
      prompt_("mini-shell@linux:~$ ") {}

int Shell::run() {
    printBanner();

    std::string rawLine;
    while (running_) {
        checkBackgroundProcesses();
        printPrompt();

        if (!readLine(rawLine)) {
            // End-of-file (Ctrl+D) reached; move to a clean new line before exiting.
            std::cout << '\n';
            break;
        }

        processLine(rawLine);
    }

    return executor_.lastExitStatus();
}

void Shell::printBanner() const {
    std::cout << "========================================\n"
              << "       LINUX MINI SHELL v1.0\n"
              << "       Custom Process Manager\n"
              << "========================================\n"
              << "Shell PID: " << getpid() << " | Parent PID: " << getppid() << "\n\n";
}

void Shell::printPrompt() const {
    // Flush stdout explicitly because the prompt does not end with a newline.
    std::cout << prompt_ << std::flush;
}

void Shell::checkBackgroundProcesses() const {
    const auto finished = executor_.reapFinishedChildren();
    for (const auto& proc : finished) {
        if (proc.signaled) {
            std::cout << "[bg] PID " << proc.pid
                      << " terminated by signal " << proc.termSignal << '\n';
        } else {
            std::cout << "[bg] PID " << proc.pid
                      << " finished (exit status " << proc.exitStatus << ")\n";
        }
    }
}

bool Shell::readLine(std::string& outLine) const {
    if (!std::getline(std::cin, outLine)) {
        return false;
    }
    return true;
}

void Shell::processLine(const std::string& line) {
    const ParseResult parsed = Parser::parse(line);

    if (!parsed.success) {
        std::cerr << parsed.errorMessage << '\n';
        executor_.setLastExitStatus(2);
        return;
    }

    if (parsed.pipeline.commands.empty()) {
        return;
    }

    if (parsed.pipeline.commands.size() > 1) {
        std::cerr << "mini-shell: pipelines (|) will be added in Phase 6\n";
        executor_.setLastExitStatus(1);
        return;
    }

    const SimpleCommand& cmd = parsed.pipeline.commands[0];

    // Minimal exit command until Phase 4 adds the full Builtins module.
    if (cmd.args.size() == 1 && cmd.args[0] == "exit") {
        std::cout << "Exiting mini-shell...\n";
        executor_.setLastExitStatus(0);
        running_ = false;
        return;
    }

    if (!cmd.inputFile.empty() || !cmd.outputFile.empty() || !cmd.errorFile.empty()) {
        std::cerr << "mini-shell: I/O redirection (<, >, >>, 2>) will be added in Phase 5\n";
        executor_.setLastExitStatus(1);
        return;
    }

    executor_.executeSingle(cmd, parsed.pipeline.background);
}
