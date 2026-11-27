#pragma once

#include "text/layout_table.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace text {

// A feature whose lookups a table runs, and the GSUB stage it runs in: HarfBuzz pauses GSUB after rvrn
// (hb_ot_shape_collect_features), so rvrn's lookups all run before any other feature's. GPOS has one stage.
struct PlannedFeature {
    std::uint32_t tag = 0;
    std::uint8_t gsubStage = 0;
};

enum class LayoutKind {
    Gsub,
    Gpos,
};

// The lookups of one table in the order they run, as HarfBuzz's map (hb_ot_map_builder_t::compile): stage by stage,
// each stage's lookups sorted by index and each once, so the font's LookupList order decides within a stage.
struct LookupPlan {
    std::vector<std::vector<std::uint16_t>> stages;
    // The features asked for that the chosen language system has, in the order asked.
    std::vector<std::uint32_t> foundFeatures;

    bool hasFeature(std::uint32_t featureTag) const;
};

// The plan for these features in the script (chosen as LayoutTable::chosenScript) and language (an OpenType
// language system tag, 0 for none): each feature's first entry in the language system, and the language system's
// required feature, run in the stage of the feature of its tag when one is asked for, else the first.
LookupPlan planLookups(const LayoutTable& table, LayoutKind kind, std::uint32_t scriptTag, std::uint32_t languageTag,
                       std::span<const PlannedFeature> features);

// The substitutions HarfBuzz's default shaper turns on for horizontal left-to-right text (common_features,
// horizontal_features in hb-ot-shape.cc) that Ocelot runs so far: rvrn in its own stage, then ltra, ltrm and those
// CSS asks always on (https://drafts.csswg.org/css-fonts-4/#default-features), calt and rclt among them.
inline constexpr std::array<PlannedFeature, 10> latinSubstitutionFeatures = {{
    {.tag = tagOf("rvrn"), .gsubStage = 0},
    {.tag = tagOf("ltra"), .gsubStage = 1},
    {.tag = tagOf("ltrm"), .gsubStage = 1},
    {.tag = tagOf("ccmp"), .gsubStage = 1},
    {.tag = tagOf("locl"), .gsubStage = 1},
    {.tag = tagOf("rlig"), .gsubStage = 1},
    {.tag = tagOf("liga"), .gsubStage = 1},
    {.tag = tagOf("clig"), .gsubStage = 1},
    {.tag = tagOf("calt"), .gsubStage = 1},
    {.tag = tagOf("rclt"), .gsubStage = 1},
}};

} // namespace text
