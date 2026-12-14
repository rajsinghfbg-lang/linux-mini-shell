#ifndef SHELL_HPP
#define SHELL_HPP

#include "Executor.hpp"

#include <string>

/**
 * @brief Core interactive shell controller.
 *
 * Manages the Read-Eval-Print Loop (REPL), terminal banner, prompt display,
 * command parsing, and process execution.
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
     * @return Exit status code of the last executed command (or 0 on normal exit).
     */
    int run();

private:
    bool running_;
    std::string prompt_;
    Executor executor_;

    void printBanner() const;
    void printPrompt() const;
    void checkBackgroundProcesses() const;
    bool readLine(std::string& outLine) const;
    void processLine(const std::string& line);
};

#endif // SHELL_HPP
