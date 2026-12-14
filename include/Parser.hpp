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
    BACKGROUND,      // &
    AND_IF,          // &&
    OR_IF            // ||
};

/**
 * @brief Logical chaining operator following a pipeline.
 */
enum class ChainOperator {
    NONE,
    AND, // &&
    OR   // ||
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
 * @brief Represents a full command pipeline (one or more piped commands).
 */
struct Pipeline {
    std::vector<SimpleCommand> commands;
    bool background = false;
};

/**
 * @brief One pipeline in a chained command line (e.g., cmd1 && cmd2 || cmd3).
 */
struct PipelineEntry {
    Pipeline pipeline;
    ChainOperator nextOp = ChainOperator::NONE;
};

/**
 * @brief Outcome of tokenizing and parsing a command line.
 */
struct ParseResult {
    bool success = false;
    std::string errorMessage;
    std::vector<Token> tokens;
    Pipeline pipeline;
    std::vector<PipelineEntry> chain;
};

/**
 * @brief Converts raw user input into structured tokens, expanding variables
 *        ($VAR, ${VAR}, $?) and building validated pipelines and chains.
 */
class Parser {
public:
    /**
     * @brief Splits raw input into lexical tokens, handling quotes, escapes, and variables.
     */
    static bool tokenize(const std::string& input,
                         std::vector<Token>& outTokens,
                         std::string& outError,
                         int lastExitStatus = 0);

    /**
     * @brief Tokenizes and parses raw input into a Pipeline/Chain structure.
     */
    static ParseResult parse(const std::string& input, int lastExitStatus = 0);

    /**
     * @brief Returns a human-readable label for a TokenType.
     */
    static std::string tokenTypeName(TokenType type);
};

#endif // PARSER_HPP
