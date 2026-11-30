#pragma once

#include "dom/known_names.h"

#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace dom {

// One document's local names, each with an id, so the tree builder's rules compare ids, not strings. The known names'
// ids are fixed by the generated table (src/dom/known_names.txt); a name the table lacks gets the next free id the
// first time this document meets it. Per document, so a page making up names grows only its own memory, freed with it.
class LocalNameTable {
public:
    LocalName intern(std::u16string_view name);

    // The id the name already has, without giving it one.
    std::optional<LocalName> find(std::u16string_view name) const;

    // The name's text, valid as long as the table. Throws std::logic_error for an id this table never gave out.
    std::u16string_view text(LocalName name) const;

private:
    // A deque, so the names never move once added and the map's views into them stay valid.
    std::deque<std::u16string> unknownNames;
    std::unordered_map<std::u16string_view, LocalName> unknownIds;
};

} // namespace dom
