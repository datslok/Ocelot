#include "token_lines.h"

#include <algorithm>
#include <format>
#include <stdexcept>

namespace test {

std::string quotedOrNull(const std::optional<std::u16string>& text) {
    return text ? quoted(*text) : "null";
}

std::string tokenLine(const html::Token& token) {
    using html::TokenType;
    switch (token.type) {
    case TokenType::doctype:
        return std::format("token DOCTYPE {} {} {} {}", quotedOrNull(token.doctype.name),
                           quotedOrNull(token.doctype.publicIdentifier), quotedOrNull(token.doctype.systemIdentifier),
                           token.doctype.forceQuirks ? 1 : 0);
    case TokenType::startTag: {
        std::vector<html::Attribute> attributes = token.attributes;
        std::ranges::sort(attributes, {}, &html::Attribute::name);
        std::string line = std::format("token StartTag {} {}", quoted(token.name), token.selfClosing ? 1 : 0);
        for (const html::Attribute& attribute : attributes) {
            line += std::format(" {} {}", quoted(attribute.name), quoted(attribute.value));
        }
        return line;
    }
    case TokenType::endTag:
        return "token EndTag " + quoted(token.name);
    case TokenType::comment:
        return "token Comment " + quoted(token.data);
    case TokenType::character:
        return "token Character " + quoted(token.data);
    case TokenType::processingInstruction:
        return std::format("token ProcessingInstruction {} {}", quoted(token.name), quoted(token.data));
    case TokenType::endOfFile:
        return "token EndOfFile";
    }
    return "token Unknown";
}

std::string errorLine(html::ParseError error, html::SourcePosition position) {
    return std::format("error {} {} {}", html::parseErrorCode(error), position.line, position.column);
}

TokenizerRun tokenizeText(std::u16string_view text, std::size_t pieceLength, const TokenizerStart& start) {
    TokenizerRun run;
    html::Tokenizer tokenizer;
    tokenizer.switchTo(start.state);
    tokenizer.setLastStartTagName(start.lastStartTagName);
    tokenizer.setErrorReporter([&](html::ParseError error, html::SourcePosition position) {
        run.errors.push_back(errorLine(error, position));
    });
    const std::size_t step = pieceLength == 0 ? std::max<std::size_t>(text.size(), 1) : pieceLength;
    std::size_t fed = 0;
    bool closed = false;
    std::u16string joinedCharacters;
    auto flushCharacters = [&] {
        if (!joinedCharacters.empty()) {
            run.tokens.push_back("token Character " + quoted(joinedCharacters));
            joinedCharacters.clear();
        }
    };
    for (;;) {
        const html::Token* token = tokenizer.nextToken();
        if (token == nullptr) {
            if (closed) {
                throw std::logic_error("the tokenizer asked for input after it was closed");
            }
            if (fed >= text.size()) {
                tokenizer.closeInput();
                closed = true;
            } else {
                tokenizer.appendInput(text.substr(fed, step));
                fed += step;
            }
            continue;
        }
        if (token->type == html::TokenType::endOfFile) {
            break;
        }
        if (token->type == html::TokenType::character) {
            joinedCharacters += token->data;
            continue;
        }
        flushCharacters();
        run.tokens.push_back(tokenLine(*token));
    }
    flushCharacters();
    return run;
}

} // namespace test
