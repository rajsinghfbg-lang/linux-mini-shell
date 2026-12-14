#include "Parser.hpp"

#include <cctype>
#include <cstdlib>

namespace {

bool isOperatorStart(char ch) {
    return ch == '|' || ch == '<' || ch == '>' || ch == '&';
}

bool isRedirectionToken(TokenType type) {
    return type == TokenType::REDIRECT_IN ||
           type == TokenType::REDIRECT_OUT ||
           type == TokenType::REDIRECT_APPEND ||
           type == TokenType::REDIRECT_ERR;
}

bool isVarStartChar(char ch) {
    return std::isalpha(static_cast<unsigned char>(ch)) || ch == '_';
}

bool isVarBodyChar(char ch) {
    return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_';
}

void flushCurrentWord(std::vector<Token>& tokens,
                      std::string& current,
                      bool& inToken) {
    if (inToken) {
        tokens.push_back({TokenType::WORD, std::move(current)});
        current.clear();
        inToken = false;
    }
}

void expandVariable(const std::string& input,
                    std::size_t& index,
                    int lastExitStatus,
                    std::string& current) {
    const std::size_t n = input.size();
    if (index + 1 >= n) {
        current.push_back('$');
        return;
    }

    const char next = input[index + 1];
    if (next == '?') {
        current += std::to_string(lastExitStatus);
        ++index;
        return;
    }

    if (next == '{') {
        const std::size_t closeBrace = input.find('}', index + 2);
        if (closeBrace != std::string::npos && closeBrace > index + 2) {
            const std::string varName = input.substr(index + 2, closeBrace - (index + 2));
            if (varName == "?") {
                current += std::to_string(lastExitStatus);
                index = closeBrace;
                return;
            }
            const char* val = std::getenv(varName.c_str());
            if (val != nullptr) {
                current += val;
            }
            index = closeBrace;
            return;
        }
        current.push_back('$');
        return;
    }

    if (!isVarStartChar(next)) {
        current.push_back('$');
        return;
    }

    std::size_t end = index + 1;
    while (end < n && isVarBodyChar(input[end])) {
        ++end;
    }

    const std::string varName = input.substr(index + 1, end - (index + 1));
    const char* val = std::getenv(varName.c_str());
    if (val != nullptr) {
        current += val;
    }
    index = end - 1;
}

} // namespace

bool Parser::tokenize(const std::string& input,
                      std::vector<Token>& outTokens,
                      std::string& outError,
                      int lastExitStatus) {
    outTokens.clear();
    outError.clear();

    enum class QuoteState { NONE, SINGLE, DOUBLE };
    QuoteState quote = QuoteState::NONE;

    std::string current;
    bool inToken = false;

    const std::size_t n = input.size();
    for (std::size_t i = 0; i < n; ++i) {
        const char ch = input[i];

        if (quote == QuoteState::SINGLE) {
            if (ch == '\'') {
                quote = QuoteState::NONE;
            } else {
                current.push_back(ch);
            }
            continue;
        }

        if (quote == QuoteState::DOUBLE) {
            if (ch == '"') {
                quote = QuoteState::NONE;
            } else if (ch == '\\') {
                if (i + 1 >= n) {
                    outError = "Syntax error: trailing backslash inside double quotes";
                    return false;
                }
                const char next = input[i + 1];
                if (next == '"' || next == '\\' || next == '$') {
                    current.push_back(next);
                    ++i;
                } else {
                    current.push_back(ch);
                }
            } else if (ch == '$') {
                expandVariable(input, i, lastExitStatus, current);
            } else {
                current.push_back(ch);
            }
            continue;
        }

        // QuoteState::NONE
        if (std::isspace(static_cast<unsigned char>(ch))) {
            flushCurrentWord(outTokens, current, inToken);
            continue;
        }

        if (ch == '\'') {
            quote = QuoteState::SINGLE;
            inToken = true;
            continue;
        }

        if (ch == '"') {
            quote = QuoteState::DOUBLE;
            inToken = true;
            continue;
        }

        if (ch == '\\') {
            if (i + 1 >= n) {
                outError = "Syntax error: trailing backslash at end of line";
                return false;
            }
            current.push_back(input[++i]);
            inToken = true;
            continue;
        }

        if (ch == '$') {
            expandVariable(input, i, lastExitStatus, current);
            inToken = true;
            continue;
        }

        // Recognize "2>" only at the start of a token so filenames like "file2>out" work properly.
        if (!inToken && ch == '2' && i + 1 < n && input[i + 1] == '>') {
            outTokens.push_back({TokenType::REDIRECT_ERR, "2>"});
            ++i;
            continue;
        }

        if (isOperatorStart(ch)) {
            flushCurrentWord(outTokens, current, inToken);

            if (ch == '>') {
                if (i + 1 < n && input[i + 1] == '>') {
                    outTokens.push_back({TokenType::REDIRECT_APPEND, ">>"});
                    ++i;
                } else {
                    outTokens.push_back({TokenType::REDIRECT_OUT, ">"});
                }
            } else if (ch == '<') {
                outTokens.push_back({TokenType::REDIRECT_IN, "<"});
            } else if (ch == '|') {
                if (i + 1 < n && input[i + 1] == '|') {
                    outTokens.push_back({TokenType::OR_IF, "||"});
                    ++i;
                } else {
                    outTokens.push_back({TokenType::PIPE, "|"});
                }
            } else if (ch == '&') {
                if (i + 1 < n && input[i + 1] == '&') {
                    outTokens.push_back({TokenType::AND_IF, "&&"});
                    ++i;
                } else {
                    outTokens.push_back({TokenType::BACKGROUND, "&"});
                }
            }
            continue;
        }

        current.push_back(ch);
        inToken = true;
    }

    if (quote == QuoteState::SINGLE) {
        outError = "Syntax error: unclosed single quote (')";
        return false;
    }
    if (quote == QuoteState::DOUBLE) {
        outError = "Syntax error: unclosed double quote (\")";
        return false;
    }

    flushCurrentWord(outTokens, current, inToken);
    return true;
}

ParseResult Parser::parse(const std::string& input, int lastExitStatus) {
    ParseResult result;

    if (!tokenize(input, result.tokens, result.errorMessage, lastExitStatus)) {
        result.success = false;
        return result;
    }

    if (result.tokens.empty()) {
        result.success = true;
        return result;
    }

    Pipeline currentPipeline;
    SimpleCommand currentCmd;
    const std::size_t count = result.tokens.size();

    for (std::size_t i = 0; i < count; ++i) {
        const Token& tok = result.tokens[i];

        if (tok.type == TokenType::WORD) {
            currentCmd.args.push_back(tok.value);
            continue;
        }

        if (isRedirectionToken(tok.type)) {
            if (i + 1 >= count || result.tokens[i + 1].type != TokenType::WORD) {
                result.errorMessage =
                    "Syntax error: expected filename after '" + tok.value + "'";
                result.success = false;
                return result;
            }

            const std::string& filename = result.tokens[++i].value;
            if (tok.type == TokenType::REDIRECT_IN) {
                currentCmd.inputFile = filename;
            } else if (tok.type == TokenType::REDIRECT_OUT) {
                currentCmd.outputFile = filename;
                currentCmd.appendOutput = false;
            } else if (tok.type == TokenType::REDIRECT_APPEND) {
                currentCmd.outputFile = filename;
                currentCmd.appendOutput = true;
            } else if (tok.type == TokenType::REDIRECT_ERR) {
                currentCmd.errorFile = filename;
            }
            continue;
        }

        if (tok.type == TokenType::PIPE) {
            if (currentCmd.args.empty()) {
                result.errorMessage = "Syntax error: unexpected token '|'";
                result.success = false;
                return result;
            }
            if (i + 1 >= count) {
                result.errorMessage = "Syntax error: unexpected end of command after '|'";
                result.success = false;
                return result;
            }
            currentPipeline.commands.push_back(std::move(currentCmd));
            currentCmd = SimpleCommand{};
            continue;
        }

        if (tok.type == TokenType::AND_IF || tok.type == TokenType::OR_IF) {
            if (currentCmd.args.empty()) {
                result.errorMessage = "Syntax error: unexpected token '" + tok.value + "'";
                result.success = false;
                return result;
            }
            if (i + 1 >= count) {
                result.errorMessage =
                    "Syntax error: unexpected end of command after '" + tok.value + "'";
                result.success = false;
                return result;
            }
            currentPipeline.commands.push_back(std::move(currentCmd));
            currentCmd = SimpleCommand{};

            PipelineEntry entry;
            entry.pipeline = std::move(currentPipeline);
            entry.nextOp = (tok.type == TokenType::AND_IF)
                               ? ChainOperator::AND
                               : ChainOperator::OR;
            result.chain.push_back(std::move(entry));
            currentPipeline = Pipeline{};
            continue;
        }

        if (tok.type == TokenType::BACKGROUND) {
            if (currentCmd.args.empty() && currentPipeline.commands.empty()) {
                result.errorMessage = "Syntax error: unexpected token '&'";
                result.success = false;
                return result;
            }
            if (i + 1 < count) {
                result.errorMessage =
                    "Syntax error: '&' must appear at the end of the command";
                result.success = false;
                return result;
            }
            currentPipeline.background = true;
            continue;
        }
    }

    if (currentCmd.args.empty()) {
        result.errorMessage = "Syntax error: missing command";
        result.success = false;
        return result;
    }

    currentPipeline.commands.push_back(std::move(currentCmd));

    PipelineEntry lastEntry;
    lastEntry.pipeline = std::move(currentPipeline);
    lastEntry.nextOp = ChainOperator::NONE;
    result.chain.push_back(std::move(lastEntry));

    // Populate result.pipeline for single-pipeline callers and tests.
    result.pipeline = result.chain[0].pipeline;
    result.success = true;
    return result;
}

std::string Parser::tokenTypeName(TokenType type) {
    switch (type) {
        case TokenType::WORD:            return "WORD";
        case TokenType::PIPE:            return "PIPE";
        case TokenType::REDIRECT_IN:     return "REDIRECT_IN";
        case TokenType::REDIRECT_OUT:    return "REDIRECT_OUT";
        case TokenType::REDIRECT_APPEND: return "REDIRECT_APPEND";
        case TokenType::REDIRECT_ERR:    return "REDIRECT_ERR";
        case TokenType::BACKGROUND:      return "BACKGROUND";
        case TokenType::AND_IF:          return "AND_IF";
        case TokenType::OR_IF:           return "OR_IF";
    }
    return "UNKNOWN";
}
