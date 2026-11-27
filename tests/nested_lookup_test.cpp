#include "context_builder.h"
#include "file_names.h"
#include "font_builder.h"
#include "gsub_font.h"
#include "test.h"

#include "base/byte_view.h"
#include "platform/mapped_file.h"
#include "platform/system_fonts.h"
#include "text/font.h"
#include "text/layout_table.h"
#include "text/lookup_plan.h"
#include "text/substitution.h"
#include "text/substitution_lookup.h"

#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <vector>

// The lookups substitution reads: the plan's, then every lookup a contextual one names, nested ones too, each once;
// those it cannot read left out, a record naming them then doing nothing. On hand-built fonts and every system face.

namespace {

using test::gsubType::chainedContext;
using test::gsubType::single;

constexpr std::uint16_t letterA = 1;

// A chained format 3 lookup matching A alone, its records naming these lookups at A.
test::LayoutLookup contextNaming(const std::vector<std::uint16_t>& lookups) {
    std::vector<test::LookupRecord> records;
    for (std::uint16_t lookup : lookups) {
        records.push_back({.sequenceIndex = 0, .lookupIndex = lookup});
    }
    return {.type = chainedContext,
            .subtables = {test::contextFormat3(
                {.chained = true, .input = {test::coverageFormat1({letterA})}, .records = records})}};
}

test::LayoutLookup aToB() {
    return {.type = single, .subtables = {test::singleSubstFormat1(test::coverageFormat1({letterA}), 1)}};
}

// The font's substitutions with ccmp, the feature listing the lookups planned.
text::Substitution substitutionOf(const test::OpenedFont& font) {
    return text::Substitution::read(font.font, text::tagOf("latn"), text::tagOf("ENG "),
                                    text::latinSubstitutionFeatures);
}

test::OpenedFont fontOf(const std::vector<test::LayoutLookup>& lookups, const std::vector<std::uint16_t>& planned) {
    return test::gsubFont({.characters = {U'A', U'B'}, .lookups = lookups, .featureLookups = planned});
}

} // namespace

// Only lookup 0 is planned; it names 1, which names 2: both read, two deep, though no feature lists them; 3, named by
// none, not read.
TEST(nestedLookupsRead) {
    const test::OpenedFont font = fontOf({contextNaming({1}), contextNaming({2}), aToB(), aToB()}, {0});
    const text::Substitution substitution = substitutionOf(font);
    CHECK_EQUAL(substitution.lookupCount(), 1u);
    REQUIRE(substitution.lookup(0) != nullptr);
    CHECK(substitution.lookup(0)->kind() == text::SubstitutionKind::Contextual);
    REQUIRE(substitution.lookup(1) != nullptr);
    REQUIRE(substitution.lookup(2) != nullptr);
    CHECK(substitution.lookup(2)->kind() == text::SubstitutionKind::Replacing);
    CHECK(substitution.lookup(3) == nullptr);
}

// A lookup naming itself, and a ring of two, are each read once, and reading ends.
TEST(lookupsNamingThemselvesReadOnce) {
    const test::OpenedFont font = fontOf({contextNaming({0, 1}), contextNaming({0}), aToB()}, {0});
    const text::Substitution substitution = substitutionOf(font);
    CHECK(substitution.lookup(0) != nullptr);
    CHECK(substitution.lookup(1) != nullptr);
    CHECK(substitution.lookup(2) == nullptr);
}

// A record naming a lookup past the list, of a type not read (alternate) or broken keeps nothing for it: applying it
// will do nothing, as in HarfBuzz. The lookup naming them is read still, and a good one named beside them, though
// the broken one comes off the work list first.
TEST(recordsNamingWhatIsNotReadKept) {
    const test::LayoutLookup alternate = {.type = 3, .subtables = {{0, 1, 0, 0}}};
    const test::LayoutLookup broken = {.type = single, .subtables = {{0, 9, 0, 0, 0, 0}}};
    const test::OpenedFont font = fontOf({contextNaming({3, 9, 1, 2}), alternate, broken, aToB()}, {0});
    const text::Substitution substitution = substitutionOf(font);
    CHECK(substitution.lookup(0) != nullptr);
    CHECK(substitution.lookup(1) == nullptr);
    CHECK(substitution.lookup(2) == nullptr);
    CHECK(substitution.lookup(3) != nullptr);
    CHECK(substitution.lookup(9) == nullptr);
}

// A contextual lookup lists the lookups its records name, subtable by subtable; another kind none. Its digest joins
// its subtables': it may start at A, not at B.
TEST(contextualLookupListsWhatItNames) {
    test::LayoutLookup twoSubtables = contextNaming({2, 1});
    twoSubtables.subtables.push_back(contextNaming({1}).subtables.front());
    const test::OpenedFont font = fontOf({twoSubtables, aToB(), aToB()}, {0});
    std::vector<std::uint16_t> named;
    const text::SubstitutionLookup lookup = test::lookupOf(font, 0);
    lookup.appendLookupIndices(named);
    CHECK(named == (std::vector<std::uint16_t>{2, 1, 1}));
    CHECK(lookup.mayStartAt(letterA));
    CHECK(!lookup.mayStartAt(letterA + 1));
    named.clear();
    test::lookupOf(font, 1).appendLookupIndices(named);
    CHECK(named.empty());
}

namespace {

// Where a face first goes wrong, "" when it does not: a contextual subtable of any lookup refused (the reader too
// strict), or a lookup named by one read left unread though it reads. Counts the contextual subtables met.
std::string faceDifference(const text::Font& font, std::size_t& contextual) {
    const auto gsub = text::readGsub(font);
    if (!gsub) {
        return "";
    }
    for (std::uint16_t index = 0; index < gsub->lookupCount(); ++index) {
        const auto lookup = gsub->lookup(index);
        const bool context = lookup && (lookup->type == test::gsubType::context || lookup->type == chainedContext);
        if (!context) {
            continue;
        }
        for (std::size_t subtable = 0; subtable < lookup->subtables.size(); ++subtable) {
            ++contextual;
            if (!text::ContextSubtable::read(lookup->subtables[subtable], lookup->type == chainedContext)) {
                return std::format("lookup {} subtable {} refused", index, subtable);
            }
        }
    }
    const text::Substitution substitution =
        text::Substitution::read(font, text::tagOf("latn"), text::tagOf("ENG "), text::latinSubstitutionFeatures);
    for (std::uint16_t index = 0; index < gsub->lookupCount(); ++index) {
        if (substitution.lookup(index) == nullptr) {
            continue;
        }
        std::vector<std::uint16_t> named;
        substitution.lookup(index)->appendLookupIndices(named);
        for (std::uint16_t nested : named) {
            if (nested >= gsub->lookupCount() || substitution.lookup(nested) != nullptr) {
                continue;
            }
            const auto lookup = gsub->lookup(nested);
            if (lookup && text::isReadSubstitutionType(lookup->type) &&
                text::SubstitutionLookup::read(*lookup, font.maxp.numGlyphs)) {
                return std::format("lookup {}, named by {}, not read", nested, index);
            }
        }
    }
    return "";
}

} // namespace

// Every system face: every contextual subtable of its GSUB reads, and every lookup Latin's substitutions name, nested
// to any depth, is read.
TEST(systemFacesReadEveryNamedLookup) {
    std::size_t contextual = 0;
    std::vector<std::string> wrong;
    for (const platform::SystemFontFace& face : platform::listSystemFonts()) {
        const auto file = platform::MappedFile::open(face.path);
        REQUIRE(file.has_value());
        const auto font = text::openFont(base::ByteView(file->bytes()), face.faceIndex);
        REQUIRE(font.has_value());
        const std::string difference = faceDifference(*font, contextual);
        if (!difference.empty()) {
            wrong.push_back(
                std::format("{} face {}: {}", test::lowercaseFileName(face.path), face.faceIndex, difference));
        }
    }
    CHECK(contextual > 1000);
    CHECK_EQUAL(wrong.empty() ? std::string() : wrong.front(), std::string());
    CHECK_EQUAL(wrong.size(), 0u);
}
