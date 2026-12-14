#include "Builtins.hpp"

#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <unistd.h>

extern char** environ;

namespace {

bool isValidEnvName(const std::string& name) {
    if (name.empty()) {
        return false;
    }
    if (!std::isalpha(static_cast<unsigned char>(name[0])) && name[0] != '_') {
        return false;
    }
    for (std::size_t i = 1; i < name.size(); ++i) {
        if (!std::isalnum(static_cast<unsigned char>(name[i])) && name[i] != '_') {
            return false;
        }
    }
    return true;
}

bool parseLongStrict(const std::string& text, long& outValue) {
    if (text.empty()) {
        return false;
    }
    errno = 0;
    char* endPtr = nullptr;
    const long val = std::strtol(text.c_str(), &endPtr, 10);
    if (errno == ERANGE || endPtr == text.c_str() || *endPtr != '\0') {
        return false;
    }
    outValue = val;
    return true;
}

} // namespace

bool Builtins::isBuiltin(const std::string& commandName) {
    return commandName == "cd" ||
           commandName == "pwd" ||
           commandName == "echo" ||
           commandName == "help" ||
           commandName == "exit" ||
           commandName == "clear" ||
           commandName == "history" ||
           commandName == "export" ||
           commandName == "unset" ||
           commandName == "env";
}

int Builtins::execute(const SimpleCommand& cmd, BuiltinContext& context) {
    if (cmd.args.empty()) {
        return 0;
    }

    const std::string& name = cmd.args[0];
    int status = 0;

    if (name == "cd") {
        status = handleCd(cmd.args, context);
    } else if (name == "pwd") {
        status = handlePwd();
    } else if (name == "echo") {
        status = handleEcho(cmd.args);
    } else if (name == "help") {
        status = handleHelp();
    } else if (name == "exit") {
        status = handleExit(cmd.args, context);
    } else if (name == "clear") {
        status = handleClear();
    } else if (name == "history") {
        status = handleHistory(cmd.args, context);
    } else if (name == "export") {
        status = handleExport(cmd.args);
    } else if (name == "unset") {
        status = handleUnset(cmd.args);
    } else if (name == "env") {
        status = handleEnv();
    } else {
        status = 127;
    }

    context.lastExitStatus = status;
    return status;
}

std::string Builtins::currentWorkingDirectory() {
    std::size_t bufSize = 256;
    std::vector<char> buffer(bufSize);

    while (true) {
        if (getcwd(buffer.data(), buffer.size()) != nullptr) {
            return std::string(buffer.data());
        }
        if (errno != ERANGE) {
            return {};
        }
        bufSize *= 2;
        buffer.resize(bufSize);
    }
}

int Builtins::handleCd(const std::vector<std::string>& args, BuiltinContext& context) {
    if (args.size() > 2) {
        std::cerr << "mini-shell: cd: too many arguments\n";
        return 1;
    }

    std::string target;
    bool printNewDir = false;

    if (args.size() == 1 || args[1] == "~") {
        const char* home = std::getenv("HOME");
        if (home == nullptr || *home == '\0') {
            std::cerr << "mini-shell: cd: HOME not set\n";
            return 1;
        }
        target = home;
    } else if (args[1] == "-") {
        if (context.previousDir.empty()) {
            std::cerr << "mini-shell: cd: OLDPWD not set\n";
            return 1;
        }
        target = context.previousDir;
        printNewDir = true;
    } else {
        target = args[1];
    }

    const std::string oldDir = currentWorkingDirectory();

    if (chdir(target.c_str()) != 0) {
        std::cerr << "mini-shell: cd: " << target << ": "
                  << std::strerror(errno) << '\n';
        return 1;
    }

    const std::string newDir = currentWorkingDirectory();
    if (!oldDir.empty()) {
        context.previousDir = oldDir;
        setenv("OLDPWD", oldDir.c_str(), 1);
    }
    if (!newDir.empty()) {
        setenv("PWD", newDir.c_str(), 1);
    }

    if (printNewDir && !newDir.empty()) {
        std::cout << newDir << '\n';
    }

    return 0;
}

int Builtins::handlePwd() {
    const std::string cwd = currentWorkingDirectory();
    if (cwd.empty()) {
        std::cerr << "mini-shell: pwd: " << std::strerror(errno) << '\n';
        return 1;
    }
    std::cout << cwd << '\n';
    return 0;
}

int Builtins::handleEcho(const std::vector<std::string>& args) {
    bool trailingNewline = true;
    std::size_t startIdx = 1;

    if (args.size() > 1 && args[1] == "-n") {
        trailingNewline = false;
        startIdx = 2;
    }

    for (std::size_t i = startIdx; i < args.size(); ++i) {
        if (i > startIdx) {
            std::cout << ' ';
        }
        std::cout << args[i];
    }

    if (trailingNewline) {
        std::cout << '\n';
    } else {
        std::cout << std::flush;
    }
    return 0;
}

int Builtins::handleHelp() {
    std::cout << "Linux Mini Shell v1.0 - Built-in Commands:\n"
              << "  cd [dir]          Change current working directory (supports ~ and -)\n"
              << "  pwd               Print current working directory\n"
              << "  echo [-n] ...     Display text arguments (supports $VAR and $?)\n"
              << "  export [K=V]      Set or display environment variables\n"
              << "  unset <VAR>       Remove an environment variable\n"
              << "  env               Display all environment variables\n"
              << "  history [N]       Show command history (or 'history clear')\n"
              << "  clear             Clear the terminal screen\n"
              << "  help              Show this help message\n"
              << "  exit [code]       Exit the shell with optional status code\n"
              << "\nProcess Manager Commands:\n"
              << "  proc              Display all active processes from /proc\n"
              << "  ps [aux]          Display shell session processes (or all with 'aux')\n"
              << "  jobs              Display active background jobs\n"
              << "  procinfo <PID>    Display detailed /proc stats for a process\n"
              << "  kill [-SIG] <PID> Send signal to PID or %jobID (default SIGTERM)\n"
              << "  wait <PID>        Wait for a background child PID or %jobID\n"
              << "\nOperators: <, >, >>, 2>, |, &, &&, ||   |   Tab: autocomplete   Up/Down: history\n";
    return 0;
}

int Builtins::handleExit(const std::vector<std::string>& args, BuiltinContext& context) {
    if (args.size() > 2) {
        std::cerr << "mini-shell: exit: too many arguments\n";
        return 1;
    }

    int exitCode = context.lastExitStatus;
    if (args.size() == 2) {
        long parsed = 0;
        if (!parseLongStrict(args[1], parsed)) {
            std::cerr << "mini-shell: exit: " << args[1]
                      << ": numeric argument required\n";
            context.shouldExit = true;
            return 2;
        }
        exitCode = static_cast<int>(parsed & 0xFF);
    }

    std::cout << "Exiting mini-shell...\n";
    context.shouldExit = true;
    return exitCode;
}

int Builtins::handleClear() {
    // ANSI escape sequence: clear entire screen and move cursor to home (1,1).
    std::cout << "\033[2J\033[H" << std::flush;
    return 0;
}

int Builtins::handleHistory(const std::vector<std::string>& args, BuiltinContext& context) {
    if (args.size() > 2) {
        std::cerr << "mini-shell: history: too many arguments\n";
        return 1;
    }

    if (args.size() == 2) {
        if (args[1] == "clear") {
            context.history.clear();
            return 0;
        }

        long count = 0;
        if (!parseLongStrict(args[1], count) || count < 0) {
            std::cerr << "mini-shell: history: invalid count '" << args[1] << "'\n";
            return 1;
        }

        const std::size_t total = context.history.size();
        const std::size_t n = static_cast<std::size_t>(count);
        const std::size_t start = (n < total) ? (total - n) : 0;

        for (std::size_t i = start; i < total; ++i) {
            std::cout << std::setw(5) << (i + 1) << "  " << context.history[i] << '\n';
        }
        return 0;
    }

    for (std::size_t i = 0; i < context.history.size(); ++i) {
        std::cout << std::setw(5) << (i + 1) << "  " << context.history[i] << '\n';
    }
    return 0;
}

int Builtins::handleExport(const std::vector<std::string>& args) {
    if (args.size() == 1) {
        return handleEnv();
    }

    int status = 0;
    for (std::size_t i = 1; i < args.size(); ++i) {
        const std::string& item = args[i];
        const std::size_t eqPos = item.find('=');
        if (eqPos == std::string::npos) {
            if (!isValidEnvName(item)) {
                std::cerr << "mini-shell: export: '" << item
                          << "': not a valid identifier\n";
                status = 1;
            }
            continue;
        }

        const std::string name = item.substr(0, eqPos);
        const std::string value = item.substr(eqPos + 1);
        if (!isValidEnvName(name)) {
            std::cerr << "mini-shell: export: '" << item
                      << "': not a valid identifier\n";
            status = 1;
            continue;
        }
        if (setenv(name.c_str(), value.c_str(), 1) != 0) {
            std::cerr << "mini-shell: export: " << std::strerror(errno) << '\n';
            status = 1;
        }
    }
    return status;
}

int Builtins::handleUnset(const std::vector<std::string>& args) {
    if (args.size() < 2) {
        std::cerr << "Usage: unset <VAR>...\n";
        return 1;
    }

    int status = 0;
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (!isValidEnvName(args[i])) {
            std::cerr << "mini-shell: unset: '" << args[i]
                      << "': not a valid identifier\n";
            status = 1;
            continue;
        }
        if (unsetenv(args[i].c_str()) != 0) {
            std::cerr << "mini-shell: unset: " << std::strerror(errno) << '\n';
            status = 1;
        }
    }
    return status;
}

int Builtins::handleEnv() {
    if (environ == nullptr) {
        return 0;
    }
    for (char** env = environ; *env != nullptr; ++env) {
        std::cout << *env << '\n';
    }
    return 0;
}
