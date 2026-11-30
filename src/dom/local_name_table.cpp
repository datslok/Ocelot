#include "dom/local_name_table.h"

#include <algorithm>
#include <cstdint>
#include <stdexcept>

namespace dom {

namespace {

std::optional<LocalName> findKnown(std::u16string_view name) {
    const auto found = std::ranges::lower_bound(knownLocalNames, name);
    if (found == knownLocalNames.end() || *found != name) {
        return std::nullopt;
    }
    return static_cast<LocalName>(found - knownLocalNames.begin());
}

} // namespace

LocalName LocalNameTable::intern(std::u16string_view name) {
    if (const std::optional<LocalName> id = find(name)) {
        return *id;
    }
    const auto id = static_cast<LocalName>(knownLocalNameCount + unknownNames.size());
    const std::u16string& kept = unknownNames.emplace_back(name);
    unknownIds.emplace(kept, id);
    return id;
}

std::optional<LocalName> LocalNameTable::find(std::u16string_view name) const {
    if (const std::optional<LocalName> known = findKnown(name)) {
        return known;
    }
    const auto found = unknownIds.find(name);
    if (found == unknownIds.end()) {
        return std::nullopt;
    }
    return found->second;
}

std::u16string_view LocalNameTable::text(LocalName name) const {
    const auto id = static_cast<std::uint32_t>(name);
    if (id < knownLocalNameCount) {
        return knownLocalNames[id];
    }
    const std::uint32_t index = id - knownLocalNameCount;
    if (index >= unknownNames.size()) {
        throw std::logic_error("LocalNameTable::text: an id from another document");
    }
    return unknownNames[index];
}

} // namespace dom
