#include "Shell.hpp"
#include "LineEditor.hpp"
#include "Parser.hpp"
#include "SignalHandler.hpp"

#include <csignal>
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

        if (!LineEditor::readLine(buildPrompt(), builtinContext_.history, rawLine)) {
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

void Shell::checkBackgroundProcesses() {
    SignalHandler::consumeSigchld();
    jobManager_.reapFinishedJobs(true);
}

void Shell::processLine(const std::string& line) {
    const ParseResult parsed = Parser::parse(line, builtinContext_.lastExitStatus);

    if (!parsed.success) {
        std::cerr << parsed.errorMessage << '\n';
        builtinContext_.lastExitStatus = 2;
        executor_.setLastExitStatus(2);
        return;
    }

    if (parsed.chain.empty()) {
        return;
    }

    // Record every non-empty syntactically valid command in history.
    builtinContext_.history.push_back(line);

    executor_.executeChain(parsed.chain, builtinContext_, jobManager_, line);

    // Discard any SIGINT flag that arrived while a foreground child was running.
    SignalHandler::consumeSigint();
}
