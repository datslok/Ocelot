#pragma once

#include "html/parse_error.h"
#include "html/token.h"
#include "html/tokenizer.h"
#include "quoted.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Tokens as text lines, in the format tools/convert_tokenizer_tests.py writes html5lib's expected tokens in, so a test
// compares lines and a failure prints both sides readably.
namespace test {

// quoted(), or null for a missing field.
std::string quotedOrNull(const std::optional<std::u16string>& text);

std::string tokenLine(const html::Token& token);
std::string errorLine(html::ParseError error, html::SourcePosition position);

// What a whole tokenization made: its token lines, characters joined, the end of file left out, then its error
// lines.
struct TokenizerRun {
    std::vector<std::string> tokens;
    std::vector<std::string> errors;
};

// Where a tokenization starts: html5lib's initial state and last start tag.
struct TokenizerStart {
    html::State state = html::State::data;
    std::u16string lastStartTagName;
};

// Tokenizes text from start, fed in pieces of pieceLength code units (all at once when 0).
TokenizerRun tokenizeText(std::u16string_view text, std::size_t pieceLength = 0, const TokenizerStart& start = {});

} // namespace test
