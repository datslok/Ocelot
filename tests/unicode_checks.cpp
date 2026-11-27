#include "unicode_checks.h"

#include <algorithm>
#include <charconv>
#include <format>
#include <functional>
#include <stdexcept>

namespace test {

namespace {

constexpr std::string_view missingPrefix = "# @missing:";

struct Range {
    char32_t first = 0;
    char32_t last = 0;
    std::string_view value;
};

std::string_view trimmed(std::string_view text) {
    const auto first = text.find_first_not_of(' ');
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(' ') - first + 1);
}

char32_t parseHex(std::string_view text) {
    std::uint32_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, 16);
    if (error != std::errc{} || end != text.data() + text.size() || value >= codePointLimit) {
        throw std::runtime_error(std::format("not a code point: '{}'", text));
    }
    return value;
}

Range parseRange(std::string_view line) {
    const auto semicolon = line.find(';');
    if (semicolon == std::string_view::npos) {
        throw std::runtime_error(std::format("no ';' in '{}'", line));
    }
    const std::string_view codePoints = trimmed(line.substr(0, semicolon));
    const auto dots = codePoints.find("..");
    const char32_t first = parseHex(codePoints.substr(0, dots));
    const char32_t last = dots == std::string_view::npos ? first : parseHex(codePoints.substr(dots + 2));
    if (last < first) {
        throw std::runtime_error(std::format("backwards range '{}'", codePoints));
    }
    return {.first = first, .last = last, .value = trimmed(line.substr(semicolon + 1))};
}

// Calls apply on each @missing and data line's range, in file order; comments and blank lines are skipped.
void forEachRange(std::string_view text, const std::function<void(const Range&)>& apply) {
    while (!text.empty()) {
        const auto end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        if (line.starts_with(missingPrefix)) {
            apply(parseRange(line.substr(missingPrefix.size())));
            continue;
        }
        line = trimmed(line.substr(0, line.find('#')));
        if (!line.empty()) {
            apply(parseRange(line));
        }
    }
}

std::uint8_t numberOf(std::string_view value, std::span<const std::string_view> names) {
    const auto found = std::ranges::find(names, value);
    if (found == names.end()) {
        throw std::runtime_error(std::format("no value named '{}'", value));
    }
    return static_cast<std::uint8_t>(found - names.begin());
}

} // namespace

std::vector<std::uint8_t> ucdValues(std::string_view text, std::span<const std::string_view> names) {
    std::vector<std::uint8_t> values(codePointLimit, unlisted);
    forEachRange(text, [&](const Range& range) {
        std::fill(values.begin() + range.first, values.begin() + range.last + 1, numberOf(range.value, names));
    });
    return values;
}

std::vector<std::uint8_t> ucdNumbers(std::string_view text, std::string_view missingName, std::uint8_t missingNumber) {
    std::vector<std::uint8_t> values(codePointLimit, unlisted);
    forEachRange(text, [&](const Range& range) {
        std::uint8_t number = missingNumber;
        if (range.value != missingName) {
            const auto [end, error] =
                std::from_chars(range.value.data(), range.value.data() + range.value.size(), number);
            if (error != std::errc{} || end != range.value.data() + range.value.size()) {
                throw std::runtime_error(std::format("not a number of a byte: '{}'", range.value));
            }
        }
        std::fill(values.begin() + range.first, values.begin() + range.last + 1, number);
    });
    return values;
}

std::vector<std::uint8_t> ucdBinaryValues(std::string_view text, std::string_view property) {
    std::vector<std::uint8_t> values(codePointLimit, 0);
    forEachRange(text, [&](const Range& range) {
        if (range.value == property) {
            std::fill(values.begin() + range.first, values.begin() + range.last + 1, 1);
        }
    });
    return values;
}

Mismatches compareEveryCodePoint(const unicode::CodePointTrie& trie, const std::vector<std::uint8_t>& expected) {
    Mismatches mismatches;
    for (char32_t codePoint = 0; codePoint < codePointLimit; ++codePoint) {
        if (trie.get(codePoint) == expected.at(codePoint)) {
            continue;
        }
        mismatches.first = mismatches.count == 0 ? codePoint : mismatches.first;
        ++mismatches.count;
    }
    return mismatches;
}

std::string trieLayoutProblem(const unicode::CodePointTrie& trie) {
    using Trie = unicode::CodePointTrie;
    constexpr std::size_t blockSize = std::size_t{1} << Trie::blockShift;
    constexpr std::size_t chunkSize = Trie::chunkMask + 1;
    if (trie.data.size() < Trie::asciiLimit) {
        return std::format("data has {} values, fewer than ASCII", trie.data.size());
    }
    if (trie.index.size() < (Trie::bmpLimit >> Trie::blockShift)) {
        return std::format("index has {} entries, fewer than the BMP's blocks", trie.index.size());
    }
    if (trie.highStart > codePointLimit || trie.highStart < Trie::bmpLimit) {
        return std::format("highStart U+{:04X} outside U+10000..U+110000", static_cast<std::uint32_t>(trie.highStart));
    }
    if (trie.chunks.size() != (trie.highStart - Trie::bmpLimit) >> Trie::chunkShift) {
        return std::format("{} chunks for highStart U+{:04X}", trie.chunks.size(),
                           static_cast<std::uint32_t>(trie.highStart));
    }
    if (!std::ranges::all_of(trie.index, [&](std::uint16_t block) { return block + blockSize <= trie.data.size(); })) {
        return "a block offset passes the end of data";
    }
    if (!std::ranges::all_of(trie.chunks,
                             [&](std::uint16_t chunk) { return chunk + chunkSize <= trie.index.size(); })) {
        return "a chunk offset passes the end of index";
    }
    return "";
}

} // namespace test
