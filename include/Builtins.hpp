#ifndef BUILTINS_HPP
#define BUILTINS_HPP

#include "Parser.hpp"

#include <string>
#include <vector>

/**
 * @brief Mutable shell state passed to built-in commands.
 */
struct BuiltinContext {
    bool shouldExit = false;
    int lastExitStatus = 0;
    std::string previousDir;
    std::vector<std::string> history;
};

/**
 * @brief Handles built-in shell commands that must execute in the shell process.
 */
class Builtins {
public:
    /**
     * @brief Returns true if commandName corresponds to a built-in command.
     */
    static bool isBuiltin(const std::string& commandName);

    /**
     * @brief Executes a built-in command and returns its exit status code.
     */
    static int execute(const SimpleCommand& cmd, BuiltinContext& context);

    /**
     * @brief Safely retrieves the current working directory via POSIX getcwd().
     */
    static std::string currentWorkingDirectory();

private:
    static int handleCd(const std::vector<std::string>& args, BuiltinContext& context);
    static int handlePwd();
    static int handleEcho(const std::vector<std::string>& args);
    static int handleHelp();
    static int handleExit(const std::vector<std::string>& args, BuiltinContext& context);
    static int handleClear();
    static int handleHistory(const std::vector<std::string>& args, BuiltinContext& context);
    static int handleExport(const std::vector<std::string>& args);
    static int handleUnset(const std::vector<std::string>& args);
    static int handleEnv();
};

#endif // BUILTINS_HPP
