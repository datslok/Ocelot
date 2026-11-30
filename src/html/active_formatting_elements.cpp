#include "html/active_formatting_elements.h"

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace html {

namespace {

// "Two elements have the same attributes if all their parsed attributes can be paired such that the two attributes in
// each pair have identical names, namespaces, and values (the order of the attributes does not matter)." A token's
// attributes have no namespace, and the tokenizer drops repeated names, so equal counts and each one found is a
// pairing.
bool sameAttributes(std::span<const Attribute> first, std::span<const Attribute> second) {
    if (first.size() != second.size()) {
        return false;
    }
    return std::ranges::all_of(
        first, [&](const Attribute& attribute) { return std::ranges::find(second, attribute) != second.end(); });
}

bool sameFamily(const ActiveFormattingElements::Entry& entry, const dom::Element& element,
                std::span<const Attribute> attributes) {
    return !entry.isMarker() && entry.element->is(element.namespaceUri(), element.localName()) &&
           sameAttributes(entry.attributes, attributes);
}

} // namespace

void ActiveFormattingElements::push(dom::Element& element, std::span<const Attribute> tokenAttributes) {
    // Step 1, the Noah's Ark clause: from the newest back to the last marker, the earliest of three of the same
    // family goes.
    constexpr int familyLimit = 3;
    int sameCount = 0;
    auto earliest = entries.end();
    for (auto entry = entries.rbegin(); entry != entries.rend() && !entry->isMarker(); ++entry) {
        if (sameFamily(*entry, element, tokenAttributes)) {
            ++sameCount;
            earliest = std::next(entry).base();
        }
    }
    if (sameCount >= familyLimit) {
        entries.erase(earliest);
    }
    // Step 2.
    entries.push_back({.element = &element, .attributes = {tokenAttributes.begin(), tokenAttributes.end()}});
}

void ActiveFormattingElements::clearToLastMarker() {
    // Steps 1 to 4: entries go from the newest until a marker has gone.
    while (!entries.empty()) {
        const bool wasMarker = entries.back().isMarker();
        entries.pop_back();
        if (wasMarker) {
            return;
        }
    }
}

bool ActiveFormattingElements::contains(const dom::Element& element) const {
    return std::ranges::any_of(entries, [&](const Entry& entry) { return entry.element == &element; });
}

dom::Element* ActiveFormattingElements::findAfterLastMarker(dom::LocalName localName) const {
    for (auto entry = entries.rbegin(); entry != entries.rend() && !entry->isMarker(); ++entry) {
        if (entry->element->is(dom::Namespace::html, localName)) {
            return entry->element;
        }
    }
    return nullptr;
}

std::size_t ActiveFormattingElements::indexOf(const dom::Element& element) const {
    const auto found = std::ranges::find_if(entries, [&](const Entry& entry) { return entry.element == &element; });
    if (found == entries.end()) {
        throw std::logic_error("ActiveFormattingElements::indexOf: the element is not in the list");
    }
    return static_cast<std::size_t>(found - entries.begin());
}

void ActiveFormattingElements::insert(std::size_t index, dom::Element& element,
                                      std::vector<Attribute> tokenAttributes) {
    if (index > entries.size()) {
        throw std::out_of_range("ActiveFormattingElements::insert: past the end");
    }
    entries.insert(entries.begin() + static_cast<std::ptrdiff_t>(index),
                   {.element = &element, .attributes = std::move(tokenAttributes)});
}

void ActiveFormattingElements::remove(const dom::Element& element) {
    const auto found = std::ranges::find_if(entries, [&](const Entry& entry) { return entry.element == &element; });
    if (found != entries.end()) {
        entries.erase(found);
    }
}

} // namespace html
