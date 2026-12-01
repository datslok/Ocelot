#pragma once

#include <string>
#include <string_view>

namespace css {

// https://drafts.csswg.org/css-syntax-3/#input-preprocessing: CR LF, lone CR and FF become LF; NUL and lone surrogates
// become U+FFFD. The tokenizer reads only text this made, so it never sees those and a 0 can mark the end of input.
std::u16string preprocess(std::u16string_view text);

} // namespace css
