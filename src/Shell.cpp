#include "Shell.hpp"
#include "Parser.hpp"
#include "SignalHandler.hpp"

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <unistd.h>

Shell::Shell() {
    const char* oldPwd = std::getenv("OLDPWD");
    if (oldPwd != nullptr) {
        builtinContext_.previousDir = oldPwd;
    }
}

int Shell::run() {
    SignalHandler::installShellHandlers();
    printBanner();

    std::string rawLine;
    while (!builtinContext_.shouldExit) {
        if (SignalHandler::sigtermReceived()) {
            std::cout << "\nReceived SIGTERM. Shutting down mini-shell...\n";
            builtinContext_.lastExitStatus = 128 + SIGTERM;
            break;
        }

        checkBackgroundProcesses();
        printPrompt();

        if (!readLine(rawLine)) {
            if (SignalHandler::sigtermReceived()) {
                std::cout << "\nReceived SIGTERM. Shutting down mini-shell...\n";
                builtinContext_.lastExitStatus = 128 + SIGTERM;
                break;
            }
            // End-of-file (Ctrl+D) reached; move to a clean new line before exiting.
            std::cout << '\n';
            break;
        }

        processLine(rawLine);
    }

    return builtinContext_.lastExitStatus;
}

void Shell::printBanner() const {
    std::cout << "========================================\n"
              << "       LINUX MINI SHELL v1.0\n"
              << "       Custom Process Manager\n"
              << "========================================\n"
              << "Shell PID: " << getpid() << " | Parent PID: " << getppid() << "\n"
              << "Type 'help' for built-in commands.\n\n";
}

std::string Shell::buildPrompt() const {
    std::string cwd = Builtins::currentWorkingDirectory();
    if (cwd.empty()) {
        cwd = "?";
    } else {
        const char* home = std::getenv("HOME");
        if (home != nullptr && *home != '\0') {
            const std::string homeStr(home);
            if (cwd == homeStr) {
                cwd = "~";
            } else if (cwd.size() > homeStr.size() &&
                       cwd.compare(0, homeStr.size(), homeStr) == 0 &&
                       cwd[homeStr.size()] == '/') {
                cwd = "~" + cwd.substr(homeStr.size());
            }
        }
    }

    return "mini-shell@linux:" + cwd + "$ ";
}

void Shell::printPrompt() const {
    // Flush stdout explicitly because the prompt does not end with a newline.
    std::cout << buildPrompt() << std::flush;
}

void Shell::checkBackgroundProcesses() {
    SignalHandler::consumeSigchld();
    jobManager_.reapFinishedJobs(true);
}

bool Shell::readLine(std::string& outLine) const {
    SignalHandler::clearSigint();
    if (!std::getline(std::cin, outLine)) {
        if (SignalHandler::consumeSigint()) {
            // Reset C/C++ stream error flags caused by EINTR on Ctrl+C and re-prompt.
            std::cin.clear();
            std::clearerr(stdin);
            outLine.clear();
            std::cout << '\n';
            return true;
        }
        return false;
    }
    if (SignalHandler::consumeSigint()) {
        outLine.clear();
        std::cout << '\n';
    }
    return true;
}

void Shell::processLine(const std::string& line) {
    const ParseResult parsed = Parser::parse(line);

    if (!parsed.success) {
        std::cerr << parsed.errorMessage << '\n';
        builtinContext_.lastExitStatus = 2;
        executor_.setLastExitStatus(2);
        return;
    }

    if (parsed.pipeline.commands.empty()) {
        return;
    }

    // Record every non-empty syntactically valid command in history.
    builtinContext_.history.push_back(line);

    const ExecutionResult res =
        executor_.executePipeline(parsed.pipeline, builtinContext_, jobManager_, line);
    builtinContext_.lastExitStatus = res.exitStatus;

    // Discard any SIGINT flag that arrived while a foreground child was running
    // (the child already handled it; print a clean newline if signaled).
    SignalHandler::consumeSigint();
}
