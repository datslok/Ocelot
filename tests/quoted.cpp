#include "quoted.h"

#include <charconv>
#include <format>
#include <stdexcept>

namespace test {

std::string quoted(std::u16string_view text) {
    std::string result = "\"";
    for (const char16_t unit : text) {
        if (unit >= 0x20 && unit <= 0x7E && unit != u'"' && unit != u'\\') {
            result += static_cast<char>(unit);
        } else {
            result += std::format("\\u{:04X}", static_cast<unsigned>(unit));
        }
    }
    return result + "\"";
}

std::u16string unquoted(std::string_view field) {
    if (field.size() < 2 || field.front() != '"' || field.back() != '"') {
        throw std::runtime_error(std::format("not a quoted string: {}", field));
    }
    const std::string_view inside = field.substr(1, field.size() - 2);
    std::u16string text;
    for (std::size_t at = 0; at < inside.size(); ++at) {
        if (inside[at] != '\\') {
            text += static_cast<char16_t>(inside[at]);
            continue;
        }
        unsigned unit = 0;
        const char* digits = inside.data() + at + 2;
        if (at + 6 > inside.size() || inside[at + 1] != 'u' ||
            std::from_chars(digits, digits + 4, unit, 16).ptr != digits + 4) {
            throw std::runtime_error(std::format("bad escape in: {}", field));
        }
        text += static_cast<char16_t>(unit);
        at += 5;
    }
    return text;
}

} // namespace test
