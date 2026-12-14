#ifndef SHELL_HPP
#define SHELL_HPP

#include "Builtins.hpp"
#include "Executor.hpp"
#include "JobManager.hpp"

#include <string>

/**
 * @brief Core interactive shell controller.
 *
 * Manages the Read-Eval-Print Loop (REPL), terminal banner, dynamic prompt,
 * command parsing, built-in execution, job tracking, and child process execution.
 */
class Shell {
public:
    Shell();
    ~Shell() = default;

    // Non-copyable to keep shell state ownership clear.
    Shell(const Shell&) = delete;
    Shell& operator=(const Shell&) = delete;

    /**
     * @brief Starts the interactive shell loop.
     * @return Exit status code of the last executed command (or explicit exit code).
     */
    int run();

private:
    Executor executor_;
    BuiltinContext builtinContext_;
    JobManager jobManager_;

    void printBanner() const;
    void printPrompt() const;
    std::string buildPrompt() const;
    void checkBackgroundProcesses();
    bool readLine(std::string& outLine) const;
    void processLine(const std::string& line);
};

#endif // SHELL_HPP
