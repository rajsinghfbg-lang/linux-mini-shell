#ifndef PARSER_HPP
#define PARSER_HPP

#include <string>
#include <vector>

/**
 * @brief Lexical token types recognized by the shell.
 */
enum class TokenType {
    WORD,
    PIPE,            // |
    REDIRECT_IN,     // <
    REDIRECT_OUT,    // >
    REDIRECT_APPEND, // >>
    REDIRECT_ERR,    // 2>
    BACKGROUND       // &
};

/**
 * @brief Single lexical unit produced by the tokenizer.
 */
struct Token {
    TokenType type;
    std::string value;
};

/**
 * @brief Represents one command in a pipeline with its arguments and redirections.
 */
struct SimpleCommand {
    std::vector<std::string> args;
    std::string inputFile;
    std::string outputFile;
    bool appendOutput = false;
    std::string errorFile;
};

/**
 * @brief Represents a full command line (one or more piped commands).
 */
struct Pipeline {
    std::vector<SimpleCommand> commands;
    bool background = false;
};

/**
 * @brief Outcome of tokenizing and parsing a command line.
 */
struct ParseResult {
    bool success = false;
    std::string errorMessage;
    std::vector<Token> tokens;
    Pipeline pipeline;
};

/**
 * @brief Converts raw user input into structured tokens and a validated Pipeline.
 */
class Parser {
public:
    /**
     * @brief Splits raw input into lexical tokens, handling quotes and escapes.
     */
    static bool tokenize(const std::string& input,
                         std::vector<Token>& outTokens,
                         std::string& outError);

    /**
     * @brief Tokenizes and parses raw input into a Pipeline structure.
     */
    static ParseResult parse(const std::string& input);

    /**
     * @brief Returns a human-readable label for a TokenType (useful for debugging/tests).
     */
    static std::string tokenTypeName(TokenType type);
};

#endif // PARSER_HPP
