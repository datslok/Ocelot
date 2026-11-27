#include "file_names.h"
#include "font_builder.h"
#include "harfbuzz_shaper.h"
#include "opened_font.h"
#include "test.h"

#include "base/byte_view.h"
#include "platform/mapped_file.h"
#include "platform/system_fonts.h"
#include "text/font.h"
#include "text/lookup_plan.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <string>
#include <vector>

// The lookups a table runs, as HarfBuzz's map orders them: stages, each sorted and each lookup once, the required
// feature, the script and language chosen; on tables written by hand, then against HarfBuzz's own plan in the test
// fonts and every face on this machine.

namespace {

using Lookups = std::vector<std::uint16_t>;

// Lookups HarfBuzz accepts: single substitutions (type 1) of format 1, deltaGlyphID 0, covering no glyph.
std::vector<test::LayoutLookup> plainLookups(std::size_t count) {
    const std::vector<std::uint8_t> emptySingle = {0, 1, 0, 6, 0, 0, 0, 1, 0, 0};
    return std::vector<test::LayoutLookup>(count, test::LayoutLookup{.type = 1, .subtables = {emptySingle}});
}

// A font of the minimal tables and this GSUB, kept with its bytes.
class GsubFont {
public:
    explicit GsubFont(test::FontTable gsub)
        : bytes(test::fontFile(test::withTable(test::minimalFont(), std::move(gsub)))) {}

    text::LayoutTable read() const {
        const auto font = text::openFont(base::ByteView(bytes));
        REQUIRE(font.has_value());
        const auto gsub = text::readGsub(*font);
        REQUIRE(gsub.has_value());
        return *gsub;
    }

private:
    std::vector<std::uint8_t> bytes;
};

test::FontTable gsubOf(const std::vector<test::LayoutScript>& scripts, const std::vector<test::LayoutFeature>& features,
                       std::size_t lookupCount) {
    return test::layoutTable(scripts, features, plainLookups(lookupCount), "GSUB");
}

constexpr std::array<text::PlannedFeature, 3> twoStages = {{
    {.tag = text::tagOf("rvrn"), .gsubStage = 0},
    {.tag = text::tagOf("ccmp"), .gsubStage = 1},
    {.tag = text::tagOf("liga"), .gsubStage = 1},
}};

// Every stage's lookups joined, sorted, each once: what HarfBuzz's collect_lookups gives.
Lookups allLookups(const text::LookupPlan& plan) {
    Lookups all;
    for (const Lookups& stage : plan.stages) {
        all.insert(all.end(), stage.begin(), stage.end());
    }
    std::ranges::sort(all);
    const auto repeated = std::ranges::unique(all);
    all.erase(repeated.begin(), repeated.end());
    return all;
}

} // namespace

// Each stage's features' lookups joined, sorted and each once; rvrn's stage first whatever the lookup order; a
// feature the language system lacks found nothing; GPOS puts every feature in one stage.
TEST(lookupPlanStages) {
    const GsubFont font(gsubOf(
        {{.tag = "latn", .defaultFeatures = {{0, 1, 2}}}},
        {{.tag = "liga", .lookups = {4, 1}}, {.tag = "rvrn", .lookups = {3}}, {.tag = "ccmp", .lookups = {1, 0}}}, 5));
    const text::LayoutTable gsub = font.read();
    const text::LookupPlan plan = text::planLookups(gsub, text::LayoutKind::Gsub, text::tagOf("latn"), 0, twoStages);
    REQUIRE_EQUAL(plan.stages.size(), 2u);
    CHECK(plan.stages[0] == (Lookups{3}));
    CHECK(plan.stages[1] == (Lookups{0, 1, 4}));
    CHECK(plan.foundFeatures ==
          (std::vector<std::uint32_t>{text::tagOf("rvrn"), text::tagOf("ccmp"), text::tagOf("liga")}));
    const text::LookupPlan gpos = text::planLookups(gsub, text::LayoutKind::Gpos, text::tagOf("latn"), 0, twoStages);
    REQUIRE_EQUAL(gpos.stages.size(), 1u);
    CHECK(gpos.stages[0] == (Lookups{0, 1, 3, 4}));
    const std::array<text::PlannedFeature, 1> kern = {{{.tag = text::tagOf("kern")}}};
    const text::LookupPlan none = text::planLookups(gsub, text::LayoutKind::Gsub, text::tagOf("latn"), 0, kern);
    CHECK(none.foundFeatures.empty());
    CHECK(!none.hasFeature(text::tagOf("kern")));
    CHECK(none.stages == (std::vector<Lookups>{{}}));
}

// The required feature's lookups run in the stage of the asked feature of its tag, else the first, even when its
// tag is not asked for.
TEST(lookupPlanRequiredFeature) {
    const std::vector<test::LayoutFeature> features = {
        {.tag = "ccmp", .lookups = {2}}, {.tag = "zzzz", .lookups = {1}}, {.tag = "liga", .lookups = {0}}};
    const GsubFont asked(gsubOf({{.tag = "latn", .defaultFeatures = {{2}}, .defaultRequiredFeature = 0}}, features, 3));
    const text::LookupPlan inItsStage =
        text::planLookups(asked.read(), text::LayoutKind::Gsub, text::tagOf("latn"), 0, twoStages);
    CHECK(inItsStage.stages == (std::vector<Lookups>{{}, {0, 2}}));
    const GsubFont unasked(
        gsubOf({{.tag = "latn", .defaultFeatures = {{2}}, .defaultRequiredFeature = 1}}, features, 3));
    const text::LookupPlan inFirst =
        text::planLookups(unasked.read(), text::LayoutKind::Gsub, text::tagOf("latn"), 0, twoStages);
    CHECK(inFirst.stages == (std::vector<Lookups>{{1}, {0}}));
}

// The script chosen as HarfBuzz (DFLT for one not listed) and the language system for the language.
TEST(lookupPlanScriptAndLanguage) {
    const GsubFont font(
        gsubOf({{.tag = "DFLT", .defaultFeatures = {{0}}},
                {.tag = "latn", .defaultFeatures = {{1}}, .languages = {{.tag = "ROM ", .features = {2}}}}},
               {{.tag = "liga", .lookups = {0}}, {.tag = "liga", .lookups = {1}}, {.tag = "liga", .lookups = {2}}}, 3));
    const text::LayoutTable gsub = font.read();
    const auto lookupsFor = [&](std::string_view script, std::uint32_t language) {
        return allLookups(text::planLookups(gsub, text::LayoutKind::Gsub, text::tagOf(script), language, twoStages));
    };
    CHECK(lookupsFor("latn", 0) == (Lookups{1}));
    CHECK(lookupsFor("latn", text::tagOf("ROM ")) == (Lookups{2}));
    CHECK(lookupsFor("latn", text::tagOf("TRK ")) == (Lookups{1}));
    CHECK(lookupsFor("cyrl", 0) == (Lookups{0}));
}

namespace {

// Our plan's lookups against HarfBuzz's for GSUB (piece 3's features, English) and GPOS (kerning alone): "" or the
// first difference.
std::string differenceFromHarfBuzz(std::span<const std::uint8_t> bytes, std::uint32_t faceIndex,
                                   const text::Font& font) {
    const auto gsub = text::readGsub(font);
    const Lookups ours = gsub ? allLookups(text::planLookups(*gsub, text::LayoutKind::Gsub, text::tagOf("latn"),
                                                             text::tagOf("ENG "), text::latinSubstitutionFeatures))
                              : Lookups{};
    const Lookups theirs = test::lookupsWithHarfBuzz(bytes, faceIndex, "GSUB", test::latinSubstitutions);
    if (ours != theirs) {
        return std::format("GSUB: {}, HarfBuzz {}", ours, theirs);
    }
    const std::array<text::PlannedFeature, 1> kern = {{{.tag = text::tagOf("kern")}}};
    const auto gpos = text::readGpos(font);
    const Lookups oursKern = gpos ? allLookups(text::planLookups(*gpos, text::LayoutKind::Gpos, text::tagOf("latn"),
                                                                 text::tagOf("ENG "), kern))
                                  : Lookups{};
    const Lookups theirsKern = test::lookupsWithHarfBuzz(bytes, faceIndex, "GPOS", test::kerningOnly);
    if (oursKern != theirsKern) {
        return std::format("GPOS: {}, HarfBuzz {}", oursKern, theirsKern);
    }
    return "";
}

} // namespace

// The test fonts, a Romanian language system HarfBuzz picks for "ro", and every face on this machine: the same lookups
// as HarfBuzz's plan.
TEST(lookupPlanMatchesHarfBuzz) {
    for (const test::TestFont* testFont : {&test::ahem, &test::dejaVuSans}) {
        const test::OpenedFont opened(*testFont);
        CHECK_EQUAL(differenceFromHarfBuzz(opened.bytes, 0, opened.font), "");
    }
    const auto romanian = test::fontFile(test::withTable(
        test::minimalFont(),
        gsubOf({{.tag = "latn", .defaultFeatures = {{0}}, .languages = {{.tag = "ROM ", .features = {1}}}}},
               {{.tag = "liga", .lookups = {0}}, {.tag = "liga", .lookups = {1}}}, 2)));
    const auto font = text::openFont(base::ByteView(romanian));
    REQUIRE(font.has_value());
    const auto gsub = text::readGsub(*font);
    REQUIRE(gsub.has_value());
    const Lookups ours = allLookups(text::planLookups(*gsub, text::LayoutKind::Gsub, text::tagOf("latn"),
                                                      text::tagOf("ROM "), text::latinSubstitutionFeatures));
    CHECK(ours == (Lookups{1}));
    CHECK_EQUAL(std::format("{}", ours),
                std::format("{}", test::lookupsWithHarfBuzz(romanian, 0, "GSUB", test::latinSubstitutions, "ro")));
}

TEST(lookupPlanMatchesHarfBuzzInSystemFaces) {
    std::size_t compared = 0;
    std::vector<std::string> different;
    for (const platform::SystemFontFace& face : platform::listSystemFonts()) {
        const auto file = platform::MappedFile::open(face.path);
        REQUIRE(file.has_value());
        const auto font = text::openFont(base::ByteView(file->bytes()), face.faceIndex);
        REQUIRE(font.has_value());
        ++compared;
        const std::string difference = differenceFromHarfBuzz(file->bytes(), face.faceIndex, *font);
        if (!difference.empty()) {
            different.push_back(
                std::format("{} face {}: {}", test::lowercaseFileName(face.path), face.faceIndex, difference));
        }
    }
    CHECK(compared > 0);
    CHECK_EQUAL(different.size(), 0u);
    for (std::size_t index = 0; index < different.size() && index < 10; ++index) {
        CHECK_EQUAL(different[index], "");
    }
}
