#include "font_builder.h"
#include "font_dump.h"
#include "test.h"

#include "base/byte_view.h"
#include "text/font.h"
#include "text/kerning.h"
#include "text/layout_table.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// Kerning: the dumps' kerning lines read back; a run of DejaVu Sans glyphs kerned as the dump's pairs add up; then the
// script picked, lookups added, glyphs skipped, a broken lookup dropped, on fonts written by hand.

namespace {

std::size_t pairCount(const test::FontDump& dump) {
    std::size_t count = 0;
    for (const auto& [index, lookup] : dump.kernLookups()) {
        count += lookup.pairs.size();
    }
    return count;
}

text::ValueRecord valueOf(const test::DumpedValue& dumped) {
    return {
        .xPlacement = static_cast<std::int32_t>(dumped.xPlacement),
        .yPlacement = static_cast<std::int32_t>(dumped.yPlacement),
        .xAdvance = static_cast<std::int32_t>(dumped.xAdvance),
        .yAdvance = static_cast<std::int32_t>(dumped.yAdvance),
    };
}

// A font of the minimal tables and these, kept with its bytes, which the kerning read from it views.
class KerningFont {
public:
    explicit KerningFont(const std::vector<test::FontTable>& tables) {
        auto all = test::minimalFont();
        for (const test::FontTable& table : tables) {
            all = test::withTable(all, table);
        }
        bytes = test::fontFile(all);
    }
    explicit KerningFont(std::vector<std::uint8_t> fontBytes) : bytes(std::move(fontBytes)) {}
    KerningFont(const KerningFont&) = delete;
    KerningFont& operator=(const KerningFont&) = delete;

    text::Kerning read(std::string_view script) const {
        const auto font = text::openFont(base::ByteView(bytes));
        if (!font) {
            throw std::runtime_error(std::format("font refused: {}", text::nameOf(font.error())));
        }
        return text::Kerning::read(*font, text::tagOf(script));
    }

private:
    std::vector<std::uint8_t> bytes;
};

std::vector<text::ValueRecord> kerned(const text::Kerning& kerning, const std::vector<std::uint16_t>& glyphs) {
    std::vector<text::ValueRecord> adjustments(glyphs.size());
    kerning.apply(glyphs, adjustments);
    return adjustments;
}

// Each glyph's x advance change alone, which the hand-written fonts move.
std::vector<std::int32_t> advancesOf(const text::Kerning& kerning, const std::vector<std::uint16_t>& glyphs) {
    std::vector<std::int32_t> advances;
    for (const text::ValueRecord& adjustment : kerned(kerning, glyphs)) {
        advances.push_back(adjustment.xAdvance);
    }
    return advances;
}

// A pair subtable of format 1 kerning glyph 1 before each right glyph by its value.
std::vector<std::uint8_t> pairsAfterGlyph1(const std::vector<std::pair<std::uint16_t, std::int16_t>>& rights) {
    std::vector<test::PairRecord> records;
    for (const auto& [right, value] : rights) {
        records.push_back({.secondGlyph = right, .first = {.xAdvance = value}});
    }
    return test::pairPosFormat1(0x0004, 0, test::coverageFormat1({1}), {records});
}

// A lookup of type 2 kerning glyphs 1 and 2 by the value.
test::LayoutLookup kernOneTwo(std::int16_t value, std::uint16_t flag = 0) {
    return {.type = 2, .flag = flag, .subtables = {pairsAfterGlyph1({{2, value}})}};
}

// A GPOS whose scripts each run their own kern feature, the one of the same index, of one lookup of that index.
test::FontTable gposOfScripts(const std::vector<std::string>& scripts, std::vector<test::LayoutLookup> lookups) {
    std::vector<test::LayoutScript> scriptRecords;
    std::vector<test::LayoutFeature> features;
    for (std::uint16_t index = 0; index < scripts.size(); ++index) {
        scriptRecords.push_back({.tag = scripts[index], .defaultFeatures = {{index}}});
        features.push_back({.tag = "kern", .lookups = {index}});
    }
    return test::layoutTable(scriptRecords, features, lookups);
}

// A GPOS whose latn runs the lookups in the order given.
test::FontTable latinLookups(std::vector<test::LayoutLookup> lookups) {
    std::vector<std::uint16_t> indices;
    for (std::uint16_t index = 0; index < lookups.size(); ++index) {
        indices.push_back(index);
    }
    return test::layoutTable({{.tag = "latn", .defaultFeatures = {{0}}}}, {{.tag = "kern", .lookups = indices}},
                             lookups);
}

using Advances = std::vector<std::int32_t>;

} // namespace

// The dump's kerning lines read back: DejaVu Sans kerns Latin with lookups 14 and 15 and every other script with 15,
// GDEF lists all but three glyphs, and the kern table holds as many pairs as GPOS.
TEST(kerningDumpReadsDejaVuSans) {
    const test::FontDump dump = test::readFontDump(test::dejaVuSans);
    CHECK_EQUAL(dump.kernScripts().size(), 20u);
    CHECK(dump.kernScripts().at("latn") == (std::vector<std::uint16_t>{14, 15}));
    CHECK(dump.kernScripts().at("DFLT") == (std::vector<std::uint16_t>{15}));
    REQUIRE_EQUAL(dump.kernLookups().size(), 2u);
    CHECK_EQUAL(dump.kernLookups().at(14).type, 2);
    CHECK_EQUAL(pairCount(dump), 2727u);
    CHECK_EQUAL(dump.glyphClasses().size(), 6250u);
    REQUIRE_EQUAL(dump.kernSubtables().size(), 1u);
    CHECK_EQUAL(dump.kernSubtables()[0].coverage, 1);
    CHECK_EQUAL(dump.kernSubtables()[0].pairs.size(), 2727u);
    CHECK_EQUAL(dump.number("kern-table", "version"), 0);
}

// Ahem has neither GPOS, GDEF nor kern: no kerning lines at all.
TEST(kerningDumpReadsAhem) {
    const test::FontDump dump = test::readFontDump(test::ahem);
    CHECK(dump.kernScripts().empty());
    CHECK(dump.kernLookups().empty());
    CHECK(dump.glyphClasses().empty());
    CHECK(dump.kernSubtables().empty());
}

// One run of every pair either DejaVu Sans Latin lookup lists, one after another, kerned as the dump's pairs add up:
// each glyph moved by the pair it starts and the one it ends, of each lookup the script runs. That sum is the right
// answer as DejaVu's lookups skip no glyph (flag 0) and never move the second glyph, which the test checks first.
// Other scripts run lookup 15 alone, as does a script GPOS does not list, through DFLT.
TEST(kerningDejaVuSansRun) {
    const KerningFont font(test::readFontBytes(test::dejaVuSans));
    const test::FontDump dump = test::readFontDump(test::dejaVuSans);
    std::map<std::pair<std::uint16_t, std::uint16_t>, std::pair<text::ValueRecord, text::ValueRecord>> pairsOf[2];
    std::vector<std::uint16_t> run;
    for (const auto& [index, lookup] : dump.kernLookups()) {
        CHECK_EQUAL(lookup.flag, 0);
        auto& pairs = pairsOf[index == 14 ? 0 : 1];
        for (const test::DumpedPair& pair : lookup.pairs) {
            CHECK(valueOf(pair.second) == text::ValueRecord{});
            pairs[{pair.left, pair.right}] = {valueOf(pair.first), valueOf(pair.second)};
            run.push_back(pair.left);
            run.push_back(pair.right);
        }
    }
    const std::vector<std::pair<std::string, std::vector<int>>> scripts = {
        {"latn", {0, 1}}, {"cyrl", {1}}, {"zzzz", {1}}};
    for (const auto& [script, lookups] : scripts) {
        const text::Kerning kerning = font.read(script);
        CHECK_EQUAL(kerning.lookupCount(), lookups.size());
        std::vector<text::ValueRecord> expected(run.size());
        for (int lookup : lookups) {
            for (std::size_t index = 0; index + 1 < run.size(); ++index) {
                const auto found = pairsOf[lookup].find({run[index], run[index + 1]});
                if (found != pairsOf[lookup].end()) {
                    expected[index] += found->second.first;
                    expected[index + 1] += found->second.second;
                }
            }
        }
        const auto adjustments = kerned(kerning, run);
        std::size_t wrong = 0;
        std::string firstWrong;
        for (std::size_t index = 0; index < run.size(); ++index) {
            if (adjustments[index] != expected[index] && wrong++ == 0) {
                firstWrong = std::format("{} glyph {} at {}: x advance {} not {}", script, run[index], index,
                                         adjustments[index].xAdvance, expected[index].xAdvance);
            }
        }
        CHECK_EQUAL(firstWrong, std::string());
        CHECK_EQUAL(wrong, 0u);
    }
}

// The script GPOS lists, whatever its features; else DFLT, dflt, then latn, the first listed; else none. A listed
// script without kern has no kerning, though DFLT has.
TEST(kerningPicksScript) {
    const std::vector<test::LayoutLookup> lookups = {kernOneTwo(-10), kernOneTwo(-20), kernOneTwo(-30)};
    const KerningFont all({gposOfScripts({"latn", "DFLT", "dflt"}, lookups)});
    CHECK(advancesOf(all.read("latn"), {1, 2}) == (Advances{-10, 0}));
    CHECK(advancesOf(all.read("DFLT"), {1, 2}) == (Advances{-20, 0}));
    CHECK(advancesOf(all.read("grek"), {1, 2}) == (Advances{-20, 0}));
    const KerningFont noDFLT({gposOfScripts({"latn", "grek", "dflt"}, lookups)});
    CHECK(advancesOf(noDFLT.read("cyrl"), {1, 2}) == (Advances{-30, 0}));
    CHECK(advancesOf(noDFLT.read("grek"), {1, 2}) == (Advances{-20, 0}));
    const KerningFont latinOnly({gposOfScripts({"latn"}, lookups)});
    CHECK(advancesOf(latinOnly.read("cyrl"), {1, 2}) == (Advances{-10, 0}));
    const KerningFont neither({gposOfScripts({"grek"}, lookups)});
    CHECK_EQUAL(neither.read("cyrl").lookupCount(), 0u);
    const KerningFont listedWithoutKern(
        {test::layoutTable({{.tag = "cyrl", .defaultFeatures = {{1}}}, {.tag = "DFLT", .defaultFeatures = {{0}}}},
                           {{.tag = "kern", .lookups = {0}}, {.tag = "mark", .lookups = {0}}}, {kernOneTwo(-10)})});
    CHECK_EQUAL(listedWithoutKern.read("cyrl").lookupCount(), 0u);
    CHECK_EQUAL(listedWithoutKern.read("grek").lookupCount(), 1u);
}

// No GPOS, or one refused, kerns nothing; an empty run is kerned too.
TEST(kerningWithoutGpos) {
    const KerningFont none(std::vector<test::FontTable>{});
    CHECK_EQUAL(none.read("latn").lookupCount(), 0u);
    CHECK(advancesOf(none.read("latn"), {1, 2}) == (Advances{0, 0}));
    auto version2 = latinLookups({kernOneTwo(-10)});
    version2.bytes[1] = 2;
    CHECK_EQUAL(KerningFont({version2}).read("latn").lookupCount(), 0u);
    CHECK(advancesOf(KerningFont({latinLookups({kernOneTwo(-10)})}).read("latn"), {}).empty());
}

// Each lookup runs over the whole run in turn, their values added; a glyph between two pairs is moved by both.
TEST(kerningLookupsAdd) {
    const KerningFont font({latinLookups({
        {.type = 2, .subtables = {pairsAfterGlyph1({{1, -1}, {2, -10}})}},
        kernOneTwo(-20),
    })});
    CHECK(advancesOf(font.read("latn"), {1, 2}) == (Advances{-30, 0}));
    CHECK(advancesOf(font.read("latn"), {1, 1, 2, 1}) == (Advances{-1, -30, 0, 0}));
}

// A pair that moves its second glyph ends there: the next pair starts after it, as HarfBuzz runs pair lookups.
TEST(kerningSecondGlyphMovedStartsNoPair) {
    const auto lookup = [](std::uint16_t valueFormat2) {
        return test::LayoutLookup{
            .type = 2,
            .subtables = {test::pairPosFormat1(
                0x0004, valueFormat2, test::coverageFormat1({1, 2}),
                {{{.secondGlyph = 2, .first = {.xAdvance = -10}, .second = {.xAdvance = -5}}},
                 {{.secondGlyph = 1, .first = {.xAdvance = -7}}}})},
        };
    };
    CHECK(advancesOf(KerningFont({latinLookups({lookup(0x0004)})}).read("latn"), {1, 2, 1}) == (Advances{-10, -5, 0}));
    CHECK(advancesOf(KerningFont({latinLookups({lookup(0)})}).read("latn"), {1, 2, 1}) == (Advances{-10, -7, 0}));
}

// Glyph 3 a mark, 4 a mark outside mark glyph set 0: a lookup ignoring marks kerns across any number of them, but
// a mark never starts a pair and a run ending in marks has no second glyph; one of flag 0 sees them; one filtering
// by set 0 skips mark 4 alone.
TEST(kerningSkipsMarks) {
    const test::FontTable gdef = test::gdefTable({
        .glyphClassDef = test::classDefFormat1(1, {1, 1, 3, 3}),
        .markGlyphSets = {{test::coverageFormat1({3})}},
        .minorVersion = 2,
    });
    const auto lookup = [](std::uint16_t flag) {
        return test::LayoutLookup{
            .type = 2, .flag = flag, .subtables = {pairsAfterGlyph1({{2, -50}})}, .markFilteringSet = 0};
    };
    const KerningFont ignoring({gdef, latinLookups({lookup(text::lookupFlag::ignoreMarks)})});
    const text::Kerning kerning = ignoring.read("latn");
    CHECK(advancesOf(kerning, {1, 3, 2}) == (Advances{-50, 0, 0}));
    CHECK(advancesOf(kerning, {1, 3, 4, 3, 2}) == (Advances{-50, 0, 0, 0, 0}));
    CHECK(advancesOf(kerning, {1, 3}) == (Advances{0, 0}));
    const auto markPairs =
        test::pairPosFormat1(0x0004, 0, test::coverageFormat1({3}), {{{.secondGlyph = 2, .first = {.xAdvance = -9}}}});
    const KerningFont markFirst(
        {gdef, latinLookups({{.type = 2, .flag = text::lookupFlag::ignoreMarks, .subtables = {markPairs}}})});
    CHECK(advancesOf(markFirst.read("latn"), {3, 2}) == (Advances{0, 0}));
    const KerningFont seeing({gdef, latinLookups({lookup(0)})});
    CHECK(advancesOf(seeing.read("latn"), {1, 3, 2}) == (Advances{0, 0, 0}));
    const KerningFont filtering({gdef, latinLookups({lookup(text::lookupFlag::useMarkFilteringSet)})});
    CHECK(advancesOf(filtering.read("latn"), {1, 4, 2}) == (Advances{-50, 0, 0}));
    CHECK(advancesOf(filtering.read("latn"), {1, 3, 2}) == (Advances{0, 0, 0}));
}

// A GDEF refused reads as none: no glyph is a mark, so none is skipped.
TEST(kerningBrokenGdefSkipsNothing) {
    const test::FontTable gdef = test::gdefTable({.glyphClassDef = test::classDefFormat1(3, {3}), .majorVersion = 2});
    const KerningFont font({gdef, latinLookups({kernOneTwo(-50, text::lookupFlag::ignoreMarks)})});
    CHECK_EQUAL(font.read("latn").lookupCount(), 1u);
    CHECK(advancesOf(font.read("latn"), {1, 3, 2}) == (Advances{0, 0, 0}));
}

// A broken pair lookup is dropped alone, and a lookup of another type is not run; the rest still kern.
TEST(kerningDropsBrokenLookupAlone) {
    auto broken = pairsAfterGlyph1({{2, -10}});
    broken[1] = 3;
    const KerningFont font({latinLookups({
        {.type = 2, .subtables = {broken}},
        {.type = 8, .subtables = {{0, 1}}},
        kernOneTwo(-20),
    })});
    const text::Kerning kerning = font.read("latn");
    CHECK_EQUAL(kerning.lookupCount(), 1u);
    CHECK(advancesOf(kerning, {1, 2}) == (Advances{-20, 0}));
}

// Spans of two lengths are the caller's bug.
TEST(kerningSpansOfTwoLengthsThrow) {
    const KerningFont font({latinLookups({kernOneTwo(-20)})});
    const text::Kerning kerning = font.read("latn");
    const std::vector<std::uint16_t> glyphs = {1, 2};
    std::vector<text::ValueRecord> adjustments(1);
    bool threw = false;
    try {
        kerning.apply(glyphs, adjustments);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);
}
