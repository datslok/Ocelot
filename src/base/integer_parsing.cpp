#include "base/integer_parsing.h"

#include "base/ascii.h"

#include <cstddef>
#include <limits>

namespace base {

std::optional<std::int64_t> parseInteger(std::u16string_view input) {
    // Steps 1 to 3.
    std::size_t position = 0;
    bool negative = false;
    // Step 4.
    while (position < input.size() && isAsciiWhitespace(char32_t{input[position]})) {
        ++position;
    }
    // Step 5.
    if (position == input.size()) {
        return std::nullopt;
    }
    // Step 6.
    if (input[position] == u'-' || input[position] == u'+') {
        negative = input[position] == u'-';
        ++position;
        if (position == input.size()) {
            return std::nullopt;
        }
    }
    // Step 7.
    if (!isAsciiDigit(char32_t{input[position]})) {
        return std::nullopt;
    }
    // Step 8, clamped: past the limit the digits only keep it there.
    constexpr std::int64_t limit = std::numeric_limits<std::int64_t>::max();
    std::int64_t value = 0;
    while (position < input.size() && isAsciiDigit(char32_t{input[position]})) {
        const std::int64_t digit = input[position] - u'0';
        value = value > (limit - digit) / 10 ? limit : value * 10 + digit;
        ++position;
    }
    // Step 9.
    return negative ? -value : value;
}

std::optional<std::int64_t> parseNonNegativeInteger(std::u16string_view input) {
    // Steps 1 to 5.
    const std::optional<std::int64_t> value = parseInteger(input);
    if (!value || *value < 0) {
        return std::nullopt;
    }
    return value;
}

} // namespace base
