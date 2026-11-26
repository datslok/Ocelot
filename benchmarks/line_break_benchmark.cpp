#include "median_seconds.h"

#include "unicode/east_asian_width.h"
#include "unicode/extended_pictographic.h"
#include "unicode/general_category.h"
#include "unicode/line_break.h"
#include "unicode/line_breaker.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// line_break_benchmark: nanoseconds a UTF-16 code unit for line breaking (docs/architecture/unicode.md, "Speed").
// 1. Real text: the machine's one symbol a character (A) against four property lookups combined into the symbol by
//    a small table (B), then the whole breaker with A. B lives only here, built from A's trie at startup.
// 2. Growth: every symbol alone and every pair alternating, at 1024 and 16384 code units; the time a code unit
//    should not grow with the text, or some text makes the breaker's re-reading past each break quadratic.

namespace {

constexpr int rounds = 5;
constexpr std::size_t sampleLength = 16384;
constexpr std::size_t shortLength = 1024;

// Article 1 of the Universal Declaration of Human Rights in eight scripts, written from memory (a sample of real
// text for timing, not a quotation to rely on), and a line of emoji with modifiers, joiners and flags.
// Pieces of one literal each, joined at startup: clang-format would split long adjacent literals differently each run.
struct Sample {
    const char* name;
    std::vector<std::u16string_view> pieces;
};

const std::vector<Sample> samples = {
    {"English",
     {u"All human beings are born free and equal in dignity and rights. ",
      u"They are endowed with reason and conscience ",
      u"and should act towards one another in a spirit of brotherhood. "}},
    {"French",
     {u"Tous les êtres humains naissent libres et égaux en dignité et en droits. ",
      u"Ils sont doués de raison et de conscience ",
      u"et doivent agir les uns envers les autres dans un esprit de fraternité. "}},
    {"Russian",
     {u"Все люди рождаются свободными и равными в своем достоинстве и правах. ", u"Они наделены разумом и совестью ",
      u"и должны поступать в отношении друг друга в духе братства. "}},
    {"Arabic",
     {u"يولد جميع الناس أحرارًا متساوين في الكرامة والحقوق. ", u"وقد وهبوا عقلاً وضميرًا ",
      u"وعليهم أن يعامل بعضهم بعضًا بروح الإخاء. "}},
    {"Hindi",
     {u"सभी मनुष्यों को गौरव और अधिकारों के मामले में ", u"जन्मजात स्वतन्त्रता और समानता प्राप्त है। ",
      u"उन्हें बुद्धि और अन्तरात्मा की देन प्राप्त है ", u"और परस्पर उन्हें भाईचारे के भाव से बर्ताव करना चाहिए। "}},
    {"Thai",
     {u"มนุษย์ทั้งหลายเกิดมามีอิสระและเสมอภาคกันในเกียรติศักดิ์และสิทธิ ", u"ต่างมีเหตุผลและมโนธรรม ",
      u"และควรปฏิบัติต่อกันด้วยเจตนารมณ์แห่งภราดรภาพ "}},
    {"Chinese", {u"人人生而自由，在尊严和权利上一律平等。", u"他们赋有理性和良心，并应以兄弟关系的精神相对待。"}},
    {"Japanese",
     {u"すべての人間は、生まれながらにして自由であり、", u"かつ、尊厳と権利とについて平等である。",
      u"人間は、理性と良心とを授けられており、", u"互いに同胞の精神をもって行動しなければならない。"}},
    {"Emoji", {u"Party 🎉 tonight! 👋🏽 See you 👨‍👩‍👧 soon 🇳🇴 ok? 😀😀 (100%) "}},
};

std::u16string repeatedTo(std::u16string_view piece, std::size_t length) {
    std::u16string text;
    while (text.size() < length) {
        text += piece;
    }
    return text;
}

// The next code point of text from position, moving position past it: a pair is one, a lone surrogate itself, as
// the breaker reads them.
char32_t nextCodePoint(std::u16string_view text, std::size_t& position) {
    const char16_t unit = text[position++];
    if (unit >= 0xD800 && unit <= 0xDBFF && position < text.size() && text[position] >= 0xDC00 &&
        text[position] <= 0xDFFF) {
        return 0x10000 + ((static_cast<char32_t>(unit) - 0xD800) << 10) + (text[position++] - 0xDC00);
    }
    return unit;
}

// B: the symbol from Line_Break, East_Asian_Width (F, W, H or not), the General_Category values the machine's
// symbols name (Mn, Mc, Pi, Pf, Cn or other), Extended_Pictographic and U+25CC, through one table. The table is
// filled from A's trie and checked: every key must give one symbol, and every code point B's symbol must be A's.
class FourLookups {
public:
    FourLookups() : symbols(keyCount, unset) {
        for (char32_t codePoint = 0; codePoint < 0x110000; ++codePoint) {
            const std::uint8_t symbol = unicode::lineBreakMachine.symbol(codePoint);
            std::uint8_t& cell = symbols[keyOf(codePoint)];
            if (cell != unset && cell != symbol) {
                consistent = false;
            }
            cell = symbol;
        }
    }

    bool isConsistent() const {
        return consistent;
    }

    std::uint8_t symbol(char32_t codePoint) const {
        return symbols[keyOf(codePoint)];
    }

    std::size_t tableBytes() const {
        return symbols.size();
    }

private:
    static constexpr std::size_t categoryKinds = 6;
    static constexpr std::size_t keyCount = unicode::lineBreakNames.size() * 2 * categoryKinds * 2 * 2;
    static constexpr std::uint8_t unset = 0xFF;

    static std::size_t categoryKind(unicode::GeneralCategory category) {
        using enum unicode::GeneralCategory;
        switch (category) {
        case Mn:
            return 1;
        case Mc:
            return 2;
        case Pi:
            return 3;
        case Pf:
            return 4;
        case Cn:
            return 5;
        default:
            return 0;
        }
    }

    static std::size_t keyOf(char32_t codePoint) {
        using enum unicode::EastAsianWidth;
        const unicode::EastAsianWidth width = unicode::eastAsianWidth(codePoint);
        std::size_t key = static_cast<std::size_t>(unicode::lineBreak(codePoint));
        key = key * 2 + (width == F || width == W || width == H ? 1 : 0);
        key = key * categoryKinds + categoryKind(unicode::generalCategory(codePoint));
        key = key * 2 + (unicode::isExtendedPictographic(codePoint) ? 1 : 0);
        return key * 2 + (codePoint == U'◌' ? 1 : 0);
    }

    std::vector<std::uint8_t> symbols;
    bool consistent = true;
};

// Nanoseconds a code unit, median of rounds, of reading every symbol of text one way; total keeps the work alive.
template <typename Lookup>
double symbolNanoseconds(std::u16string_view text, Lookup lookup, std::uint64_t& total) {
    const double seconds = benchmark::medianSeconds(rounds, [&] {
        for (std::size_t position = 0; position < text.size();) {
            total += lookup(nextCodePoint(text, position));
        }
    });
    return seconds * 1e9 / static_cast<double>(text.size());
}

double breakerNanoseconds(std::u16string_view text, std::uint64_t& total) {
    const double seconds = benchmark::medianSeconds(rounds, [&] {
        unicode::LineBreaker breaker(text);
        while (const std::optional<unicode::BreakOpportunity> opportunity = breaker.next()) {
            total += opportunity->position;
        }
    });
    return seconds * 1e9 / static_cast<double>(text.size());
}

void realText(const FourLookups& four, std::uint64_t& total) {
    std::printf("Real text, ns a code unit, median of %d rounds, %zu code units each:\n\n", rounds, sampleLength);
    std::printf("%-10s %12s %12s %10s %10s\n", "text", "A: symbol", "B: four", "breaker", "B breaker");
    for (const Sample& sample : samples) {
        std::u16string whole;
        for (const std::u16string_view piece : sample.pieces) {
            whole += piece;
        }
        const std::u16string text = repeatedTo(whole, sampleLength);
        const double oneLookup =
            symbolNanoseconds(text, [](char32_t c) { return unicode::lineBreakMachine.symbol(c); }, total);
        const double fourLookups = symbolNanoseconds(text, [&](char32_t c) { return four.symbol(c); }, total);
        const double breaker = breakerNanoseconds(text, total);
        // B's breaker: A's, with B's lookup in place of A's.
        std::printf("%-10s %12.2f %12.2f %10.2f %10.2f\n", sample.name, oneLookup, fourLookups, breaker,
                    breaker - oneLookup + fourLookups);
    }
}

// One code point a reachable symbol: the first that has it.
std::vector<char32_t> symbolExamples() {
    std::vector<char32_t> examples(unicode::lineBreakMachine.symbolNames.size(), 0);
    std::vector<bool> found(examples.size(), false);
    for (char32_t codePoint = 0; codePoint < 0x110000; ++codePoint) {
        const std::uint8_t symbol = unicode::lineBreakMachine.symbol(codePoint);
        if (!found[symbol]) {
            found[symbol] = true;
            examples[symbol] = codePoint;
        }
    }
    std::vector<char32_t> reachable;
    for (std::size_t symbol = 0; symbol < examples.size(); ++symbol) {
        if (found[symbol]) {
            reachable.push_back(examples[symbol]);
        }
    }
    return reachable;
}

std::u16string utf16(char32_t codePoint) {
    if (codePoint < 0x10000) {
        return std::u16string(1, static_cast<char16_t>(codePoint));
    }
    const char32_t offset = codePoint - 0x10000;
    return {static_cast<char16_t>(0xD800 + (offset >> 10)), static_cast<char16_t>(0xDC00 + (offset & 0x3FF))};
}

struct Growth {
    std::u16string piece;
    double ratio = 0;
};

// The time a code unit at 16384 over the time at 1024: about 1 when the breaker's cost grows with the text's length.
double growthRatio(std::u16string_view piece, std::uint64_t& total) {
    return breakerNanoseconds(repeatedTo(piece, sampleLength), total) /
           breakerNanoseconds(repeatedTo(piece, shortLength), total);
}

void growth(std::uint64_t& total) {
    const std::vector<char32_t> examples = symbolExamples();
    std::vector<Growth> results;
    for (const char32_t first : examples) {
        results.push_back({.piece = utf16(first), .ratio = growthRatio(utf16(first), total)});
        for (const char32_t second : examples) {
            const std::u16string piece = utf16(first) + utf16(second);
            results.push_back({.piece = piece, .ratio = growthRatio(piece, total)});
        }
    }
    std::ranges::sort(results, [](const Growth& left, const Growth& right) { return left.ratio > right.ratio; });
    std::printf("\nGrowth: %zu texts (%zu symbols alone and in pairs), ns a code unit at %zu over at %zu.\n",
                results.size(), examples.size(), sampleLength, shortLength);
    std::printf("Largest five (about 1 is flat; 16 would be quadratic):\n");
    for (std::size_t index = 0; index < 5 && index < results.size(); ++index) {
        std::printf("  %5.2f  ", results[index].ratio);
        for (const char16_t unit : results[index].piece) {
            std::printf("%04X ", static_cast<unsigned>(unit));
        }
        std::printf("\n");
    }
}

} // namespace

int main() {
    const FourLookups four;
    if (!four.isConsistent()) {
        std::printf("B's key does not decide the symbol: a symbol depends on something B does not read.\n");
        return 1;
    }
    for (char32_t codePoint = 0; codePoint < 0x110000; ++codePoint) {
        if (four.symbol(codePoint) != unicode::lineBreakMachine.symbol(codePoint)) {
            std::printf("B gives another symbol than A for U+%04X.\n", static_cast<unsigned>(codePoint));
            return 1;
        }
    }
    std::printf("B's table: %zu bytes, the same symbol as A for every code point.\n\n", four.tableBytes());
    std::uint64_t total = 0;
    realText(four, total);
    growth(total);
    std::printf("\n(checksum %llu)\n", static_cast<unsigned long long>(total));
    return 0;
}
