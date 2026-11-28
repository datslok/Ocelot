#pragma once

#include "html/named_character_references.h"

#include <cstddef>
#include <string_view>

namespace html {

// A named character reference's name, read one character at a time: the range of the sorted table whose names start
// with what has been read narrows by a binary search per character, and the longest whole name met is kept, so the
// spec's "maximum number of characters" needs no lookahead and survives input that arrives in pieces. Cost: about
// log2(2231), 11 comparisons, a character.
class NamedCharacterReferenceMatcher {
public:
    // Narrows to the names continuing with character: false when none does, and nothing changes.
    bool advance(char32_t character);

    // The longest whole name read so far, or nullptr.
    const NamedCharacterReference* match() const {
        return longest;
    }

    // Starts again, nothing read.
    void reset();

private:
    std::size_t first = 0;
    std::size_t last = namedCharacterReferenceCount;
    // How many characters have been read: every name in [first, last) starts with them.
    std::size_t depth = 0;
    const NamedCharacterReference* longest = nullptr;
};

// A reference's name, without "&".
std::string_view nameOf(const NamedCharacterReference& reference);

} // namespace html
