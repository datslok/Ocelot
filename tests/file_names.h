#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>

namespace test {

// The path as UTF-8: path::string() goes through the system's code page, which may not hold every name.
inline std::string utf8Of(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

// A path's file name in lower case, to match Windows' font files however they are spelled.
inline std::string lowercaseFileName(const std::filesystem::path& path) {
    std::string text = utf8Of(path.filename());
    std::ranges::transform(text, text.begin(),
                           [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    return text;
}

} // namespace test
