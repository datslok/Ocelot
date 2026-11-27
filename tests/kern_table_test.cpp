#include "font_builder.h"
#include "font_dump.h"
#include "test.h"

#include "base/byte_view.h"
#include "text/font.h"
#include "text/kern_table.h"

#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The kern table: DejaVu Sans's every pair against fontTools' dump; then both headers, the subtables left out, lengths,
// HarfBuzz's split of a value, each refusal, on tables written by hand.

namespace {

// A font of the minimal tables and this kern table, or none, kept with its bytes, which the subtables view.
class KernFont {
public:
    explicit KernFont(std::optional<test::FontTable> kern)
        : bytes(test::fontFile(kern ? test::withTable(test::minimalFont(), *kern) : test::minimalFont())) {}
    explicit KernFont(std::vector<std::uint8_t> fontBytes) : bytes(std::move(fontBytes)) {}
    KernFont(const KernFont&) = delete;
    KernFont& operator=(const KernFont&) = delete;

    std::expected<text::KernTable, text::FontError> table() const {
        const auto font = text::openFont(base::ByteView(bytes));
        if (!font) {
            throw std::runtime_error(std::format("font refused: {}", text::nameOf(font.error())));
        }
        return text::readKernTable(*font);
    }

    // The subtables, which must read.
    std::vector<text::KernSubtable> read() const {
        const auto kern = table();
        REQUIRE(kern.has_value());
        return kern->subtables;
    }

private:
    std::vector<std::uint8_t> bytes;
};

std::string_view refusalOf(const test::FontTable& kern) {
    const auto subtables = KernFont(kern).table();
    return subtables ? "read" : text::nameOf(subtables.error());
}

// Each subtable's pair count, which says which subtables were kept.
std::vector<std::uint16_t> pairCounts(const test::FontTable& kern) {
    std::vector<std::uint16_t> counts;
    for (const text::KernSubtable& subtable : KernFont(kern).read()) {
        counts.push_back(subtable.pairCount());
    }
    return counts;
}

// A format 0 subtable of these many pairs, glyph 1 before glyphs 1, 2, 3..., each kerned by -10 times its right.
test::KernSubtableFields pairsOfCount(std::uint16_t count, std::uint8_t coverage = 0x01) {
    test::KernSubtableFields fields{.coverage = coverage};
    for (std::uint16_t right = 1; right <= count; ++right) {
        fields.pairs.push_back({.left = 1, .right = right, .value = static_cast<std::int16_t>(-10 * right)});
    }
    return fields;
}

const test::KernSubtableFields threePairs = {
    .pairs = {{.left = 1, .right = 2, .value = -20}, {.left = 1, .right = 5, .value = 30}, {.left = 4, .right = 2}},
};

} // namespace

// DejaVu Sans's one subtable gives every pair the dump lists its value and no other a value: each left glyph the dump
// names with every right glyph, and every left glyph with each right glyph it names.
TEST(kernTableDejaVuSansEveryPair) {
    const KernFont font(test::readFontBytes(test::dejaVuSans));
    const auto subtables = font.read();
    const test::FontDump dump = test::readFontDump(test::dejaVuSans);
    REQUIRE_EQUAL(subtables.size(), 1u);
    const text::KernSubtable& subtable = subtables[0];
    const auto& dumped = dump.kernSubtables()[0].pairs;
    CHECK_EQUAL(std::size_t{subtable.pairCount()}, dumped.size());
    std::map<std::pair<std::uint16_t, std::uint16_t>, std::int64_t> expected;
    std::set<std::uint16_t> lefts;
    std::set<std::uint16_t> rights;
    for (const test::DumpedKernPair& pair : dumped) {
        expected[{pair.left, pair.right}] = pair.value;
        lefts.insert(pair.left);
        rights.insert(pair.right);
    }
    std::size_t wrong = 0;
    std::string firstWrong;
    const auto compare = [&](std::uint16_t left, std::uint16_t right) {
        const auto found = expected.find({left, right});
        const std::optional<std::int64_t> want =
            found == expected.end() ? std::nullopt : std::optional<std::int64_t>(found->second);
        const auto got = subtable.value(left, right);
        const std::optional<std::int64_t> gotWide = got ? std::optional<std::int64_t>(*got) : std::nullopt;
        if (gotWide != want && wrong++ == 0) {
            firstWrong =
                std::format("pair {} {}: {} not {}", left, right, gotWide.value_or(-99999), want.value_or(-99999));
        }
    };
    constexpr std::uint32_t glyphCount = 6253;
    for (std::uint16_t left : lefts) {
        for (std::uint32_t right = 0; right < glyphCount; ++right) {
            compare(left, static_cast<std::uint16_t>(right));
        }
    }
    for (std::uint32_t left = 0; left < glyphCount; ++left) {
        for (std::uint16_t right : rights) {
            compare(static_cast<std::uint16_t>(left), right);
        }
    }
    CHECK_EQUAL(firstWrong, std::string());
    CHECK_EQUAL(wrong, 0u);
}

// Both headers read the same pairs; a pair not listed, on either side of one listed, has no value; a value of 0 is
// listed.
TEST(kernTableBothHeaders) {
    for (bool apple : {false, true}) {
        auto fields = threePairs;
        fields.coverage = apple ? 0x00 : 0x01;
        const KernFont font(test::kernTable({fields}, apple));
        const auto subtables = font.read();
        REQUIRE_EQUAL(subtables.size(), 1u);
        CHECK(subtables[0].value(1, 2) == -20);
        CHECK(subtables[0].value(1, 5) == 30);
        CHECK(subtables[0].value(4, 2) == 0);
        for (const auto& [left, right] : std::vector<std::pair<std::uint16_t, std::uint16_t>>{
                 {0, 0}, {1, 1}, {1, 3}, {1, 6}, {2, 2}, {4, 1}, {4, 3}, {5, 5}}) {
            CHECK(subtables[0].value(left, right) == std::nullopt);
        }
    }
}

// HarfBuzz's split: value >> 1 (rounded down) onto the first glyph's advance, the rest onto the second's advance and
// x placement.
TEST(kernTableSplitsValues) {
    const KernFont font(test::kernTable({{.pairs = {{.left = 1, .right = 2, .value = -75},
                                                    {.left = 1, .right = 3, .value = 75},
                                                    {.left = 1, .right = 4, .value = -1},
                                                    {.left = 1, .right = 5, .value = -32768}}}}));
    const auto subtables = font.read();
    REQUIRE_EQUAL(subtables.size(), 1u);
    const auto split = [&](std::uint16_t right) {
        const auto adjustment = subtables[0].adjustment(1, right);
        REQUIRE(adjustment.has_value());
        CHECK(!adjustment->positionsSecond);
        CHECK_EQUAL(adjustment->first.xPlacement, 0);
        CHECK_EQUAL(adjustment->first.yAdvance, 0);
        CHECK_EQUAL(adjustment->second.xPlacement, adjustment->second.xAdvance);
        return std::pair(adjustment->first.xAdvance, adjustment->second.xAdvance);
    };
    CHECK(split(2) == std::pair(-38, -37));
    CHECK(split(3) == std::pair(37, 38));
    CHECK(split(4) == std::pair(-1, 0));
    CHECK(split(5) == std::pair(-16384, -16384));
    CHECK(subtables[0].adjustment(1, 6) == std::nullopt);
}

// Left out as HarfBuzz leaves them: Microsoft's subtables without the horizontal bit or with cross-stream, Apple's
// vertical, cross-stream or variation ones, any format but 0. Minimum and override are not read.
TEST(kernTableLeavesOutSubtables) {
    CHECK(pairCounts(test::kernTable({
              pairsOfCount(1, 0x00),
              pairsOfCount(2, 0x05),
              pairsOfCount(3, 0x03),
              pairsOfCount(4, 0x09),
              {.format = 2, .otherFormat = {0, 0, 0, 0, 0, 0, 0, 0}},
              pairsOfCount(5, 0x01),
          })) == (std::vector<std::uint16_t>{3, 4, 5}));
    CHECK(pairCounts(test::kernTable(
              {
                  pairsOfCount(1, 0x80),
                  pairsOfCount(2, 0x40),
                  pairsOfCount(3, 0x20),
                  {.format = 1, .coverage = 0x00, .otherFormat = {0, 0}},
                  pairsOfCount(4, 0x00),
                  pairsOfCount(5, 0x01),
              },
              true)) == (std::vector<std::uint16_t>{4, 5}));
}

namespace {

// Whether the table read says it has a state machine and a cross-stream subtable, as "machine cross".
std::string notedOf(const test::FontTable& kern) {
    const auto read = KernFont(kern).table();
    REQUIRE(read.has_value());
    return std::format("{} {}", read->hasStateMachine ? "machine" : "-", read->hasCrossStream ? "cross" : "-");
}

} // namespace

// The subtables we do not run that still change marks (text/kern_table.h): a format 1 anywhere, a cross-stream
// subtable of either header's flag, read or not.
TEST(kernTableNotesStateMachineAndCrossStream) {
    CHECK_EQUAL(notedOf(test::kernTable({threePairs})), "- -");
    CHECK_EQUAL(notedOf(test::kernTable({threePairs, {.format = 1, .otherFormat = {0, 0}}})), "machine -");
    CHECK_EQUAL(notedOf(test::kernTable({pairsOfCount(2, 0x05), threePairs})), "- cross");
    CHECK_EQUAL(notedOf(test::kernTable({pairsOfCount(2, 0x40)}, true)), "- cross");
    CHECK_EQUAL(notedOf(test::kernTable({pairsOfCount(2, 0x04)}, true)), "- -");
}

// A subtable's length finds the next, bytes between them unread; the last one's length is not read, as fonts past
// 64 KB wrap it (16 on Windows) or clamp it (Corbel Bold), whatever it says.
TEST(kernTableLengths) {
    auto padded = pairsOfCount(2);
    padded.length = 6 + 8 + 2 * 6 + 4;
    auto kern = test::kernTable({padded, pairsOfCount(3)});
    // The 4 bytes of padding after the first subtable: insert them where its pairs end.
    kern.bytes.insert(kern.bytes.begin() + 4 + 6 + 8 + 12, {0xFF, 0xFF, 0xFF, 0xFF});
    CHECK(pairCounts(kern) == (std::vector<std::uint16_t>{2, 3}));
    for (std::uint32_t length : {0u, 1u, 6u, 65535u}) {
        auto last = pairsOfCount(3);
        last.length = length;
        CHECK(pairCounts(test::kernTable({pairsOfCount(2), last})) == (std::vector<std::uint16_t>{2, 3}));
    }
    auto appleLast = pairsOfCount(3, 0x00);
    appleLast.length = 0;
    CHECK(pairCounts(test::kernTable({appleLast}, true)) == (std::vector<std::uint16_t>{3}));
}

// No kern table; a header cut short or of a version but 0 and Apple's 1.0.
TEST(kernTableRefusals) {
    CHECK_EQUAL(refusalOf(test::kernTable({})), "read");
    const auto missing = KernFont(std::nullopt).table();
    CHECK(!missing && missing.error() == text::FontError::MissingTable);
    auto cut = test::kernTable({});
    cut.bytes.resize(3);
    CHECK_EQUAL(refusalOf(cut), "BadKern");
    auto appleCut = test::kernTable({}, true);
    appleCut.bytes.resize(7);
    CHECK_EQUAL(refusalOf(appleCut), "BadKern");
    auto version1 = test::kernTable({});
    version1.bytes[1] = 1;
    CHECK_EQUAL(refusalOf(version1), "BadKern");
    auto apple2 = test::kernTable({}, true);
    apple2.bytes[1] = 2;
    CHECK_EQUAL(refusalOf(apple2), "BadKern");
}

// A subtable broken is dropped alone: pairs out of order, a pair twice, pairs past its length (not the last) or past
// the table, its format 0 header cut short. A subtable whose length cannot reach past its own header, or a subtable
// header cut short, ends the table: the ones before are kept.
TEST(kernTableDropsBrokenSubtableAlone) {
    auto outOfOrder = pairsOfCount(3);
    std::swap(outOfOrder.pairs[0], outOfOrder.pairs[1]);
    auto twice = pairsOfCount(3);
    twice.pairs[1] = twice.pairs[0];
    CHECK(pairCounts(test::kernTable({pairsOfCount(1), outOfOrder, twice, pairsOfCount(4)})) ==
          (std::vector<std::uint16_t>{1, 4}));
    auto pastLength = pairsOfCount(3);
    pastLength.length = 6 + 8 + 2 * 6;
    auto kern = test::kernTable({pastLength, pairsOfCount(2)});
    // The length ends at the first subtable's third pair (1, 3, -30), which reads as the last subtable's header:
    // format 0xFF, left out.
    CHECK(pairCounts(kern).empty());
    auto pastTable = test::kernTable({pairsOfCount(1), pairsOfCount(3)});
    pastTable.bytes.resize(pastTable.bytes.size() - 1);
    CHECK(pairCounts(pastTable) == (std::vector<std::uint16_t>{1}));
    auto format0Cut = test::kernTable({pairsOfCount(1), {.pairs = {}}});
    format0Cut.bytes.resize(format0Cut.bytes.size() - 2);
    CHECK(pairCounts(format0Cut) == (std::vector<std::uint16_t>{1}));
    for (std::uint32_t length : {0u, 5u, 6u}) {
        auto tooShort = pairsOfCount(2);
        tooShort.length = length;
        CHECK(pairCounts(test::kernTable({pairsOfCount(1), tooShort, pairsOfCount(3)})) ==
              (std::vector<std::uint16_t>{1}));
    }
    auto headerCut = test::kernTable({pairsOfCount(1), pairsOfCount(2)});
    headerCut.bytes.resize(4 + 6 + 8 + 6 + 3);
    CHECK(pairCounts(headerCut) == (std::vector<std::uint16_t>{1}));

    // A length of 4 inside its own 6-byte header, behind which a whole subtable is written: the length is refused, as
    // HarfBuzz refuses a subtable shorter than its header, so the hidden subtable is not read.
    test::ByteWriter hidden;
    hidden.u16(0).u16(3);
    const auto first = test::kernTable({pairsOfCount(1)}).bytes;
    hidden.bytes.insert(hidden.bytes.end(), first.begin() + 4, first.end());
    // The second subtable's version and length, then its format and flags, which are the hidden one's version.
    hidden.u16(0).u16(4).u8(0).u8(0x01);
    // The hidden subtable's length, format and flags, then one pair.
    hidden.u16(6 + 8 + 6).u8(0).u8(0x01).u16(1).zeros(6).u16(1).u16(2).i16(-20);
    CHECK(pairCounts({.tag = "kern", .bytes = hidden.bytes}) == (std::vector<std::uint16_t>{1}));
}

// Cut at every length, both headers' tables read or are refused, and every pair of every subtable read is answered:
// nothing throws.
TEST(kernTableEveryCutNeverThrows) {
    for (bool apple : {false, true}) {
        const auto whole = test::kernTable({pairsOfCount(2, apple ? 0x00 : 0x01),
                                            {.format = 2, .otherFormat = {0, 0}},
                                            pairsOfCount(3, apple ? 0x00 : 0x01)},
                                           apple);
        for (std::size_t length = 0; length <= whole.bytes.size(); ++length) {
            auto cut = whole;
            cut.bytes.resize(length);
            const KernFont font(cut);
            const auto kern = font.table();
            if (!kern) {
                continue;
            }
            for (const text::KernSubtable& subtable : kern->subtables) {
                for (std::uint16_t left = 0; left < 6; ++left) {
                    for (std::uint16_t right = 0; right < 6; ++right) {
                        static_cast<void>(subtable.adjustment(left, right));
                    }
                }
            }
        }
    }
}
