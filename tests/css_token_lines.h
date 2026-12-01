#pragma once

#include "css/tokenizer.h"

#include <string>
#include <string_view>
#include <vector>

namespace test {

// A token as one line in tools/convert_css_parsing_tests.py's format; a block or function as its opening token.
std::string tokenLine(const css::Tokenizer& tokenizer, const css::Token& token);

// Text's component values as lines in tools/convert_css_parsing_tests.py's format, the text preprocessed first.
// Tokens are nested into functions and blocks as https://drafts.csswg.org/css-syntax-3/#consume-component-value
// nests them, a closing token ending only the innermost open one; the parser's own steps take this over (ROADMAP.md,
// the CSS parser's step b).
std::vector<std::string> componentValueLines(std::u16string_view text, css::UnicodeRanges ranges);

} // namespace test
