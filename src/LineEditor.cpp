#include "LineEditor.hpp"
#include "Builtins.hpp"
#include "ProcessManager.hpp"
#include "SignalHandler.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <iostream>
#include <set>
#include <sstream>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>

namespace {

class UniqueDir {
public:
    explicit UniqueDir(DIR* dir = nullptr) : dir_(dir) {}
    ~UniqueDir() {
        if (dir_ != nullptr) {
            closedir(dir_);
        }
    }
    UniqueDir(const UniqueDir&) = delete;
    UniqueDir& operator=(const UniqueDir&) = delete;
    DIR* get() const { return dir_; }
    bool valid() const { return dir_ != nullptr; }

private:
    DIR* dir_;
};

class ScopedRawTerminal {
public:
    ScopedRawTerminal() {
        if (tcgetattr(STDIN_FILENO, &orig_) == 0) {
            struct termios raw = orig_;
            raw.c_lflag &= static_cast<tcflag_t>(~(ECHO | ICANON));
            raw.c_cc[VMIN] = 1;
            raw.c_cc[VTIME] = 0;
            if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == 0) {
                active_ = true;
            }
        }
    }

    ~ScopedRawTerminal() {
        if (active_) {
            tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_);
        }
    }

    ScopedRawTerminal(const ScopedRawTerminal&) = delete;
    ScopedRawTerminal& operator=(const ScopedRawTerminal&) = delete;

    bool active() const { return active_; }

private:
    struct termios orig_ {};
    bool active_ = false;
};

bool isExecutableFile(const std::string& fullPath) {
    struct stat st {};
    if (stat(fullPath.c_str(), &st) != 0) {
        return false;
    }
    if (S_ISDIR(st.st_mode)) {
        return false;
    }
    return access(fullPath.c_str(), X_OK) == 0;
}

bool isDirectoryPath(const std::string& fullPath) {
    struct stat st {};
    if (stat(fullPath.c_str(), &st) != 0) {
        return false;
    }
    return S_ISDIR(st.st_mode);
}

void collectMatchingFiles(const std::string& tokenPrefix,
                          std::set<std::string>& outMatches) {
    std::string dirPath = ".";
    std::string dirPrefix;
    std::string filePrefix = tokenPrefix;

    const std::size_t slashPos = tokenPrefix.rfind('/');
    if (slashPos != std::string::npos) {
        dirPrefix = tokenPrefix.substr(0, slashPos + 1);
        dirPath = dirPrefix.empty() ? "/" : dirPrefix;
        filePrefix = tokenPrefix.substr(slashPos + 1);
    }

    UniqueDir dir(opendir(dirPath.c_str()));
    if (!dir.valid()) {
        return;
    }

    while (const dirent* entry = readdir(dir.get())) {
        const std::string name(entry->d_name);
        if (filePrefix.empty() && (name == "." || name == "..")) {
            continue;
        }
        if (name.rfind(filePrefix, 0) == 0) {
            std::string candidate = dirPrefix + name;
            const std::string fullCheck =
                (dirPath == "." ? name : (dirPrefix + name));
            if (isDirectoryPath(fullCheck)) {
                candidate.push_back('/');
            }
            outMatches.insert(candidate);
        }
    }
}

void collectMatchingCommands(const std::string& prefix,
                             std::set<std::string>& outMatches) {
    static const char* const kShellCommands[] = {
        "cd", "pwd", "echo", "help", "exit", "clear", "history",
        "export", "unset", "env",
        "proc", "jobs", "ps", "kill", "wait", "procinfo"
    };

    for (const char* cmd : kShellCommands) {
        const std::string s(cmd);
        if (s.rfind(prefix, 0) == 0) {
            outMatches.insert(s);
        }
    }

    if (prefix.find('/') != std::string::npos) {
        collectMatchingFiles(prefix, outMatches);
        return;
    }

    const char* pathEnv = std::getenv("PATH");
    if (pathEnv == nullptr) {
        return;
    }

    std::istringstream pathStream(pathEnv);
    std::string dirItem;
    while (std::getline(pathStream, dirItem, ':')) {
        if (dirItem.empty()) {
            dirItem = ".";
        }
        UniqueDir dir(opendir(dirItem.c_str()));
        if (!dir.valid()) {
            continue;
        }
        while (const dirent* entry = readdir(dir.get())) {
            const std::string name(entry->d_name);
            if (name.rfind(prefix, 0) != 0) {
                continue;
            }
            if (isExecutableFile(dirItem + "/" + name)) {
                outMatches.insert(name);
            }
        }
    }
}

void redrawLine(const std::string& prompt, const std::string& buffer) {
    std::cout << "\r\033[K" << prompt << buffer << std::flush;
}

} // namespace

std::string LineEditor::longestCommonPrefix(const std::vector<std::string>& items) {
    if (items.empty()) {
        return {};
    }
    std::string prefix = items[0];
    for (std::size_t i = 1; i < items.size(); ++i) {
        std::size_t j = 0;
        while (j < prefix.size() && j < items[i].size() && prefix[j] == items[i][j]) {
            ++j;
        }
        prefix.resize(j);
        if (prefix.empty()) {
            break;
        }
    }
    return prefix;
}

std::vector<std::string> LineEditor::completeToken(const std::string& tokenPrefix,
                                                 bool isFirstWord) {
    std::set<std::string> matches;
    if (isFirstWord) {
        collectMatchingCommands(tokenPrefix, matches);
    } else {
        collectMatchingFiles(tokenPrefix, matches);
    }
    return std::vector<std::string>(matches.begin(), matches.end());
}

bool LineEditor::readLine(const std::string& prompt,
                          const std::vector<std::string>& history,
                          std::string& outLine) {
    if (!isatty(STDIN_FILENO)) {
        std::cout << prompt << std::flush;
        SignalHandler::clearSigint();
        if (!std::getline(std::cin, outLine)) {
            if (SignalHandler::consumeSigint()) {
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

    std::cout << prompt << std::flush;
    ScopedRawTerminal rawMode;
    if (!rawMode.active()) {
        SignalHandler::clearSigint();
        if (!std::getline(std::cin, outLine)) {
            if (SignalHandler::consumeSigint()) {
                std::cin.clear();
                std::clearerr(stdin);
                outLine.clear();
                std::cout << '\n';
                return true;
            }
            return false;
        }
        return true;
    }

    outLine.clear();
    std::size_t historyIdx = history.size();
    std::string savedDraft;

    while (true) {
        SignalHandler::clearSigint();
        char ch = '\0';
        const ssize_t nread = read(STDIN_FILENO, &ch, 1);

        if (nread < 0) {
            if (errno == EINTR) {
                if (SignalHandler::sigtermReceived()) {
                    return false;
                }
                if (SignalHandler::consumeSigint()) {
                    std::cout << "^C\n" << std::flush;
                    outLine.clear();
                    return true;
                }
                continue;
            }
            return false;
        }

        if (nread == 0) {
            if (outLine.empty()) {
                return false;
            }
            continue;
        }

        // Ctrl+D on empty line -> EOF
        if (ch == 4) {
            if (outLine.empty()) {
                return false;
            }
            continue;
        }

        // Ctrl+C (if received as byte in raw mode)
        if (ch == 3) {
            std::cout << "^C\n" << std::flush;
            outLine.clear();
            return true;
        }

        // Enter
        if (ch == '\n' || ch == '\r') {
            std::cout << '\n' << std::flush;
            return true;
        }

        // Backspace / DEL
        if (ch == 127 || ch == '\b') {
            if (!outLine.empty()) {
                outLine.pop_back();
                redrawLine(prompt, outLine);
            }
            continue;
        }

        // Escape sequence (Up / Down arrow history navigation)
        if (ch == 27) {
            char seq[2] = {0, 0};
            if (read(STDIN_FILENO, &seq[0], 1) == 1 &&
                read(STDIN_FILENO, &seq[1], 1) == 1 &&
                seq[0] == '[') {
                if (seq[1] == 'A' && !history.empty()) {
                    if (historyIdx == history.size()) {
                        savedDraft = outLine;
                    }
                    if (historyIdx > 0) {
                        --historyIdx;
                        outLine = history[historyIdx];
                        redrawLine(prompt, outLine);
                    }
                } else if (seq[1] == 'B') {
                    if (historyIdx < history.size()) {
                        ++historyIdx;
                        outLine = (historyIdx == history.size()) ? savedDraft : history[historyIdx];
                        redrawLine(prompt, outLine);
                    }
                }
            }
            continue;
        }

        // Tab completion
        if (ch == '\t') {
            const std::size_t lastSpace = outLine.find_last_of(" \t");
            const std::size_t tokenStart =
                (lastSpace == std::string::npos) ? 0 : (lastSpace + 1);
            const std::string prefix = outLine.substr(tokenStart);
            const bool isFirstWord = (tokenStart == 0);

            const auto matches = completeToken(prefix, isFirstWord);
            if (matches.size() == 1) {
                const std::string& match = matches[0];
                outLine.replace(tokenStart, prefix.size(), match);
                if (match.back() != '/') {
                    outLine.push_back(' ');
                }
                redrawLine(prompt, outLine);
            } else if (matches.size() > 1) {
                const std::string common = longestCommonPrefix(matches);
                if (common.size() > prefix.size()) {
                    outLine.replace(tokenStart, prefix.size(), common);
                    redrawLine(prompt, outLine);
                } else {
                    std::cout << '\n';
                    const std::size_t limit = std::min<std::size_t>(matches.size(), 30);
                    for (std::size_t i = 0; i < limit; ++i) {
                        std::cout << matches[i] << "  ";
                    }
                    if (matches.size() > limit) {
                        std::cout << "... (" << (matches.size() - limit) << " more)";
                    }
                    std::cout << '\n';
                    redrawLine(prompt, outLine);
                }
            }
            continue;
        }

        // Printable ASCII / normal characters
        if (static_cast<unsigned char>(ch) >= 32) {
            outLine.push_back(ch);
            std::cout << ch << std::flush;
        }
    }
}
