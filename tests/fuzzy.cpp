#include "fuzzy.h"

#include "base/ascii.h"

#include <array>
#include <charconv>
#include <deque>
#include <vector>

namespace test {

namespace {

// Python's str.split(separator): every piece, empty ones too.
std::vector<std::string_view> splitAll(std::string_view text, char separator) {
    std::vector<std::string_view> pieces;
    std::size_t start = 0;
    for (std::size_t at = text.find(separator); at != std::string_view::npos; at = text.find(separator, start)) {
        pieces.push_back(text.substr(start, at - start));
        start = at + 1;
    }
    pieces.push_back(text.substr(start));
    return pieces;
}

// Python's int(x.strip()) on a manifest value. Python also takes a sign, underscores between digits and Unicode white
// space; WPT's metas use none, so ASCII digits alone.
std::optional<std::uint64_t> integerOf(std::string_view text) {
    text = base::stripAsciiWhitespace(text);
    std::uint64_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || error != std::errc() || end != text.data() + text.size()) {
        return std::nullopt;
    }
    return value;
}

// "min-max" or one value for both. Python's tuple unpacking refuses more than one dash with its own error; it is
// reported as any other bad range.
std::optional<FuzzyRange> rangeOf(std::string_view text) {
    const std::vector<std::string_view> bounds = splitAll(text, '-');
    if (bounds.size() > 2) {
        return std::nullopt;
    }
    const std::optional<std::uint64_t> min = integerOf(bounds.front());
    const std::optional<std::uint64_t> max = integerOf(bounds.back());
    if (!min || !max) {
        return std::nullopt;
    }
    return FuzzyRange{.min = *min, .max = *max};
}

constexpr std::array<std::string_view, 2> argumentNames = {"maxDifference", "totalPixels"};

} // namespace

std::expected<FuzzyMeta, std::string> parseFuzzy(std::string_view content) {
    FuzzyMeta meta;
    // parse_ref_keyed_meta: the reference before the last colon.
    std::string_view value = content;
    if (const std::size_t colon = content.rfind(':'); colon != std::string_view::npos) {
        meta.reference = std::string(content.substr(0, colon));
        value = content.substr(colon + 1);
    }
    const std::vector<std::string_view> ranges = splitAll(value, ';');
    if (ranges.size() != 2) {
        return std::unexpected("Malformed fuzzy value " + std::string(value));
    }
    std::array<std::optional<FuzzyRange>, argumentNames.size()> named;
    std::deque<FuzzyRange> positional;
    for (std::string_view rangeText : ranges) {
        std::optional<std::size_t> name;
        if (const std::size_t equals = rangeText.find('='); equals != std::string_view::npos) {
            const std::string_view nameText = base::stripAsciiWhitespace(rangeText.substr(0, equals));
            rangeText = base::stripAsciiWhitespace(rangeText.substr(equals + 1));
            for (std::size_t index = 0; index < argumentNames.size(); ++index) {
                if (argumentNames[index] == nameText) {
                    name = index;
                }
            }
            if (!name) {
                return std::unexpected(std::string(nameText) + " is not a valid fuzzy property");
            }
            if (named[*name]) {
                return std::unexpected("Got multiple values for argument " + std::string(nameText));
            }
        }
        const std::optional<FuzzyRange> range = rangeOf(rangeText);
        if (!range) {
            return std::unexpected("Fuzzy value " + std::string(rangeText) + " must be a range of integers");
        }
        if (name) {
            named[*name] = range;
        } else {
            positional.push_back(*range);
        }
    }
    // Each argument its named value, else the next positional one; two ranges with distinct names always fill both.
    std::array<FuzzyRange, argumentNames.size()> values;
    for (std::size_t index = 0; index < argumentNames.size(); ++index) {
        if (named[index]) {
            values[index] = *named[index];
        } else {
            values[index] = positional.front();
            positional.pop_front();
        }
    }
    meta.fuzzy = {.maxDifference = values[0], .totalPixels = values[1]};
    return meta;
}

bool equalWithin(const std::optional<Fuzzy>& fuzzy, std::uint64_t maxDifference, std::uint64_t differingPixels) {
    // check_pass also treats 0-0;0-0 as no fuzzy; the rule below gives the same answer for it, as no pixel differing
    // and no channel off always go together.
    if (!fuzzy) {
        return differingPixels == 0 && maxDifference == 0;
    }
    const FuzzyRange& allowedPerChannel = fuzzy->maxDifference;
    const FuzzyRange& allowedDifferent = fuzzy->totalPixels;
    return (differingPixels == 0 && allowedDifferent.min == 0) || (maxDifference == 0 && allowedPerChannel.min == 0) ||
           (allowedPerChannel.min <= maxDifference && maxDifference <= allowedPerChannel.max &&
            allowedDifferent.min <= differingPixels && differingPixels <= allowedDifferent.max);
}

} // namespace test
