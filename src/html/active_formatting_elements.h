#pragma once

#include "dom/element.h"
#include "html/token.h"

#include <cstddef>
#include <span>
#include <vector>

namespace html {

// https://html.spec.whatwg.org/multipage/parsing.html#the-list-of-active-formatting-elements: the formatting elements
// still open, oldest first, and the markers that keep formatting out of applet, object, marquee, template, td, th and
// caption. Each element keeps its token's attributes, from which reconstructing makes copies of it. Memory is an entry
// per open formatting element; pushing walks the entries after the last marker, as in Blink.
class ActiveFormattingElements {
public:
    // A marker has no element.
    struct Entry {
        dom::Element* element = nullptr;
        std::vector<Attribute> attributes;

        bool isMarker() const {
            return element == nullptr;
        }
    };

    bool empty() const {
        return entries.empty();
    }
    std::size_t size() const {
        return entries.size();
    }
    // From the oldest: 0 is the least recently added.
    const Entry& at(std::size_t index) const {
        return entries.at(index);
    }

    void pushMarker() {
        entries.push_back({});
    }
    // https://html.spec.whatwg.org/multipage/parsing.html#push-onto-the-list-of-active-formatting-elements, with the
    // attributes of the token the element was created for.
    void push(dom::Element& element, std::span<const Attribute> tokenAttributes);
    // https://html.spec.whatwg.org/multipage/parsing.html#clear-the-list-of-active-formatting-elements-up-to-the-last-marker
    void clearToLastMarker();

    bool contains(const dom::Element& element) const;
    // The HTML element of this name after the last marker, or after the start with no marker: null if none.
    dom::Element* findAfterLastMarker(dom::LocalName localName) const;
    void remove(const dom::Element& element);
    // The index of an element in the list, which must hold it.
    std::size_t indexOf(const dom::Element& element) const;
    // Inserts an entry before an index (size() for last), with no Noah's Ark: the adoption agency's bookmark.
    void insert(std::size_t index, dom::Element& element, std::vector<Attribute> tokenAttributes);
    // The entry at this index now stands for a new element made from the same token: reconstructing's step 9.
    void replace(std::size_t index, dom::Element& newElement) {
        entries.at(index).element = &newElement;
    }

private:
    std::vector<Entry> entries;
};

} // namespace html
