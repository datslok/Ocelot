#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace base {

// https://html.spec.whatwg.org/multipage/common-microsyntaxes.html#rules-for-parsing-integers: null for the spec's
// error. Unlike the spec's unbounded integer, a value past int64's range is clamped to it, as Chromium clamps to int:
// attributes compare it against small numbers, so clamping changes no answer.
std::optional<std::int64_t> parseInteger(std::u16string_view input);

// https://html.spec.whatwg.org/multipage/common-microsyntaxes.html#rules-for-parsing-non-negative-integers
std::optional<std::int64_t> parseNonNegativeInteger(std::u16string_view input);

} // namespace base
