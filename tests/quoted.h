#pragma once

#include <string>
#include <string_view>

// Strings as they appear in the lines tools/convert_tokenizer_tests.py and convert_css_parsing_tests.py write, so
// tests compare lines and a failure prints both sides readably.
namespace test {

// A string quoted: printable ASCII but " and backslash as itself, every other UTF-16 code unit as \uXXXX.
std::string quoted(std::u16string_view text);

// A quoted field read back. Throws on a malformed one (the generated file is wrong).
std::u16string unquoted(std::string_view field);

} // namespace test
