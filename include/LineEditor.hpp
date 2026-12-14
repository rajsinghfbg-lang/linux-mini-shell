#ifndef LINE_EDITOR_HPP
#define LINE_EDITOR_HPP

#include <string>
#include <vector>

/**
 * @brief Interactive terminal line reader with basic Tab completion and history navigation.
 *
 * Falls back automatically to std::getline() when stdin is not a TTY (e.g., pipes/tests).
 */
class LineEditor {
public:
    /**
     * @brief Reads a line after displaying prompt.
     * @param prompt Prompt string to render.
     * @param history Current command history for Up/Down arrow navigation.
     * @param outLine Output string receiving the entered line.
     * @return true if a line was read (or interrupted by SIGINT), false on EOF (Ctrl+D).
     */
    static bool readLine(const std::string& prompt,
                         const std::vector<std::string>& history,
                         std::string& outLine);

    /**
     * @brief Returns completion candidates for the token currently under the cursor.
     */
    static std::vector<std::string> completeToken(const std::string& buffer,
                                                  bool isFirstWord);

    /**
     * @brief Computes the longest common prefix of a non-empty string list.
     */
    static std::string longestCommonPrefix(const std::vector<std::string>& items);
};

#endif // LINE_EDITOR_HPP
