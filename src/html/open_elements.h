#pragma once

#include "dom/element.h"

#include <cstddef>
#include <vector>

namespace html {

// https://html.spec.whatwg.org/multipage/parsing.html#finish-parsing-the-children: run when an element leaves the
// stack of open elements, and by the adoption agency for an element it replaces.
void finishParsingChildren(dom::Element& element);

// The element types that end each kind of scope:
// https://html.spec.whatwg.org/multipage/parsing.html#has-an-element-in-the-specific-scope.
enum class Scope { normal, listItem, button, table };

// https://html.spec.whatwg.org/multipage/parsing.html#the-stack-of-open-elements: the html element first, the current
// node last. Memory is a pointer per open element; a scope check walks up from the current node to the first
// element ending the scope, so it costs at most the nesting depth.
class OpenElements {
public:
    bool empty() const {
        return elements.empty();
    }
    std::size_t size() const {
        return elements.size();
    }
    // From the top: 0 is the html element.
    dom::Element& at(std::size_t index) const {
        return *elements.at(index);
    }
    dom::Element& currentNode() const {
        return *elements.back();
    }

    void push(dom::Element& element) {
        elements.push_back(&element);
    }
    // https://html.spec.whatwg.org/multipage/parsing.html#pop-the-current-node: removing the current node, which
    // finishes parsing its children.
    void pop();
    // https://html.spec.whatwg.org/multipage/parsing.html#remove-an-element-from-the-stack-of-open-elements, wherever
    // it is in the stack: step 1 removes it, step 2 finishes parsing its children. Nothing for an element not in it.
    void remove(dom::Element& element);
    // The adoption agency's edits by position: the index of an element in the stack (which must hold it), replacing,
    // inserting before an index (size() for last), removing, which is removing an element from the stack as above.
    // Replacing finishes nothing: the adoption agency finishes the replaced element's children itself.
    std::size_t indexOf(const dom::Element& element) const;
    void replace(std::size_t index, dom::Element& element) {
        elements.at(index) = &element;
    }
    void insert(std::size_t index, dom::Element& element);
    void removeAt(std::size_t index);

    bool contains(const dom::Element& element) const;
    bool containsHtml(dom::LocalName localName) const;

    // Has an element in scope that is an HTML element with this local name.
    bool hasInScope(dom::LocalName localName, Scope scope) const;
    // Has this very element in scope.
    bool hasInScope(const dom::Element& target, Scope scope) const;
    // Has an HTML h1 to h6 in scope.
    bool hasHeadingInScope() const;

    // Pops the current node until an HTML element with this local name has been popped.
    void popUntil(dom::LocalName localName);
    // Pops the current node until this element has been popped.
    void popUntil(const dom::Element& element);
    void popUntilHeading();

private:
    template <typename Matches>
    bool hasInScope(Matches matches, Scope scope) const;
    template <typename Matches>
    void popUntil(Matches matches);

    std::vector<dom::Element*> elements;
};

} // namespace html
