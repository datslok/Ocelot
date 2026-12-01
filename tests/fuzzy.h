#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

namespace test {

/*
 * WPT's reftest fuzziness (https://web-platform-tests.org/writing-tests/reftests.html, docs/research/REFTESTS.md):
 * how far two pictures may differ and still match. Parsed as wptrunner's manifest parses <meta name=fuzzy content>
 * (tools/manifest/sourcefile.py, SourceFile.fuzzy and parse_ref_keyed_meta), checked as its check_pass
 * (tools/wptrunner/wptrunner/executors/base.py).
 */

// Inclusive.
struct FuzzyRange {
    std::uint64_t min = 0;
    std::uint64_t max = 0;
};

struct Fuzzy {
    // The largest difference of any pixel's red, green or blue.
    FuzzyRange maxDifference;
    // How many pixels differ at all.
    FuzzyRange totalPixels;
};

struct FuzzyMeta {
    // The reference it is for, as written (before the content's last colon), unresolved; none for any reference.
    std::optional<std::string> reference;
    Fuzzy fuzzy;
};

// One meta's content, or the manifest's error for it.
std::expected<FuzzyMeta, std::string> parseFuzzy(std::string_view content);

// check_pass for one pair: whether pictures this far apart count as equal. Without fuzzy, exact.
bool equalWithin(const std::optional<Fuzzy>& fuzzy, std::uint64_t maxDifference, std::uint64_t differingPixels);

} // namespace test
