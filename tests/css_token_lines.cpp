#include "css_token_lines.h"

#include "css/preprocess.h"
#include "quoted.h"

#include <format>
#include <optional>

namespace test {

namespace {

using css::Token;
using css::TokenType;

// A numeric value as C's %.6g prints it, -0 as 0, as the converter writes it.
std::string number(double value) {
    const std::string text = std::format("{:.6g}", value);
    return text == "-0" ? "0" : text;
}

std::string numericLine(const css::Tokenizer& tokenizer, const Token& token, std::string_view kind) {
    const std::string_view numberType = token.has(css::TokenFlag::numberType) ? "number" : "integer";
    return std::format("{} {} {} {}", kind, quoted(tokenizer.numericText(token)), number(tokenizer.numericValue(token)),
                       numberType);
}

std::string tokenLine(const css::Tokenizer& tokenizer, const Token& token) {
    switch (token.type) {
    case TokenType::ident:
        return "ident " + quoted(tokenizer.value(token));
    case TokenType::function:
        return "function " + quoted(tokenizer.value(token));
    case TokenType::atKeyword:
        return "at-keyword " + quoted(tokenizer.value(token));
    case TokenType::hash:
        return std::format("hash {} {}", quoted(tokenizer.value(token)),
                           token.has(css::TokenFlag::idHash) ? "id" : "unrestricted");
    case TokenType::string:
        return "string " + quoted(tokenizer.value(token));
    case TokenType::badString:
        return "bad-string";
    case TokenType::url:
        return "url " + quoted(tokenizer.value(token));
    case TokenType::badUrl:
        return "bad-url";
    case TokenType::delim:
        return "delim " + quoted(std::u16string(1, tokenizer.delim(token)));
    case TokenType::number:
        return numericLine(tokenizer, token, "number");
    case TokenType::percentage:
        return numericLine(tokenizer, token, "percentage");
    case TokenType::dimension:
        return numericLine(tokenizer, token, "dimension") + " " + quoted(tokenizer.unit(token));
    case TokenType::unicodeRange: {
        const css::UnicodeRange range = tokenizer.unicodeRange(token);
        return std::format("unicode-range {} {}", static_cast<unsigned>(range.start), static_cast<unsigned>(range.end));
    }
    case TokenType::whitespace:
        return "whitespace";
    case TokenType::cdo:
        return "CDO";
    case TokenType::cdc:
        return "CDC";
    case TokenType::colon:
        return "colon";
    case TokenType::semicolon:
        return "semicolon";
    case TokenType::comma:
        return "comma";
    case TokenType::openSquare:
        return "block [";
    case TokenType::closeSquare:
        return "token ]";
    case TokenType::openParenthesis:
        return "block (";
    case TokenType::closeParenthesis:
        return "token )";
    case TokenType::openCurly:
        return "block {";
    case TokenType::closeCurly:
        return "token }";
    case TokenType::endOfFile:
        break;
    }
    return "end of file";
}

// The token that ends what token opens (https://drafts.csswg.org/css-syntax-3/#consume-simple-block's mirror), if
// it opens anything.
std::optional<TokenType> closerOf(TokenType type) {
    switch (type) {
    case TokenType::function:
    case TokenType::openParenthesis:
        return TokenType::closeParenthesis;
    case TokenType::openSquare:
        return TokenType::closeSquare;
    case TokenType::openCurly:
        return TokenType::closeCurly;
    default:
        return std::nullopt;
    }
}

} // namespace

std::vector<std::string> componentValueLines(std::u16string_view text, css::UnicodeRanges ranges) {
    const std::u16string preprocessed = css::preprocess(text);
    css::Tokenizer tokenizer(preprocessed);
    std::vector<std::string> lines;
    // The closing tokens of the functions and blocks open, innermost last.
    std::vector<TokenType> open;
    for (Token token = tokenizer.next(ranges); token.type != TokenType::endOfFile; token = tokenizer.next(ranges)) {
        if (!open.empty() && token.type == open.back()) {
            open.pop_back();
            continue;
        }
        lines.push_back(std::string(2 * open.size(), ' ') + tokenLine(tokenizer, token));
        if (const std::optional<TokenType> closer = closerOf(token.type)) {
            open.push_back(*closer);
        }
    }
    return lines;
}

} // namespace test
