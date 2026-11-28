#include "html/named_character_reference_matcher.h"

#include <algorithm>
#include <ranges>

namespace html {

std::string_view nameOf(const NamedCharacterReference& reference) {
    return {namedCharacterReferenceNames + reference.nameOffset, reference.nameLength};
}

bool NamedCharacterReferenceMatcher::advance(char32_t character) {
    // Every name is ASCII.
    if (character > 0x7F) {
        return false;
    }
    // The range's names all start with the depth characters read; one of them may be exactly those, and sorts first.
    std::size_t from = first;
    if (from < last && namedCharacterReferences[from].nameLength == depth) {
        ++from;
    }
    // Past that one, every name is longer than depth, so its character at depth exists.
    const auto candidates =
        std::ranges::subrange(namedCharacterReferences.begin() + from, namedCharacterReferences.begin() + last);
    const auto found =
        std::ranges::equal_range(candidates, static_cast<char>(character), {},
                                 [this](const NamedCharacterReference& reference) { return nameOf(reference)[depth]; });
    if (found.empty()) {
        return false;
    }
    first = static_cast<std::size_t>(found.begin() - namedCharacterReferences.begin());
    last = static_cast<std::size_t>(found.end() - namedCharacterReferences.begin());
    ++depth;
    if (namedCharacterReferences[first].nameLength == depth) {
        longest = &namedCharacterReferences[first];
    }
    return true;
}

void NamedCharacterReferenceMatcher::reset() {
    first = 0;
    last = namedCharacterReferenceCount;
    depth = 0;
    longest = nullptr;
}

} // namespace html
