#include "text/lookup_plan.h"

#include <algorithm>
#include <iterator>

namespace text {

namespace {

std::uint8_t stageOf(const PlannedFeature& feature, LayoutKind kind) {
    return kind == LayoutKind::Gsub ? feature.gsubStage : 0;
}

void sortAndMerge(std::vector<std::uint16_t>& lookups) {
    std::ranges::sort(lookups);
    const auto repeated = std::ranges::unique(lookups);
    lookups.erase(repeated.begin(), repeated.end());
}

} // namespace

bool LookupPlan::hasFeature(std::uint32_t featureTag) const {
    return std::ranges::contains(foundFeatures, featureTag);
}

// hb_ot_map_builder_t::compile's steps for features all on: the required feature's stage is that of the asked
// feature of its tag, else 0; each stage takes the required feature's lookups when it is the required's stage, then
// each found feature's, then sorts and merges them.
LookupPlan planLookups(const LayoutTable& table, LayoutKind kind, std::uint32_t scriptTag, std::uint32_t languageTag,
                       std::span<const PlannedFeature> features) {
    LookupPlan plan;
    std::uint8_t stageCount = 1;
    for (const PlannedFeature& feature : features) {
        stageCount = std::max<std::uint8_t>(stageCount, stageOf(feature, kind) + 1);
    }
    plan.stages.resize(stageCount);
    const auto script = table.chosenScript(scriptTag);
    if (!script) {
        return plan;
    }
    const LanguageSystem languageSystem = table.languageSystem(*script, languageTag);
    if (const auto required = languageSystem.requiredFeature()) {
        std::uint8_t requiredStage = 0;
        for (const PlannedFeature& feature : features) {
            if (feature.tag == table.featureTag(*required)) {
                requiredStage = stageOf(feature, kind);
            }
        }
        std::ranges::copy(table.featureLookups(*required), std::back_inserter(plan.stages[requiredStage]));
    }
    for (const PlannedFeature& feature : features) {
        const auto index = table.featureIndex(languageSystem, feature.tag);
        if (!index) {
            continue;
        }
        plan.foundFeatures.push_back(feature.tag);
        std::ranges::copy(table.featureLookups(*index), std::back_inserter(plan.stages[stageOf(feature, kind)]));
    }
    for (std::vector<std::uint16_t>& stage : plan.stages) {
        sortAndMerge(stage);
    }
    return plan;
}

} // namespace text
