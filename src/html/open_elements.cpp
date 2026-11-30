#include "html/open_elements.h"

#include "dom/element_steps.h"

#include "html/element_categories.h"

#include <algorithm>
#include <stdexcept>

namespace html {

namespace {

using dom::LocalName;
using dom::Namespace;

// https://html.spec.whatwg.org/multipage/parsing.html#has-an-element-in-scope: the list every scope but table's
// starts from.
bool endsNormalScope(const dom::Element& element) {
    const LocalName localName = element.localName();
    switch (element.namespaceUri()) {
    case Namespace::html:
        return localName == LocalName::applet || localName == LocalName::caption || localName == LocalName::html ||
               localName == LocalName::table || localName == LocalName::td || localName == LocalName::th ||
               localName == LocalName::marquee || localName == LocalName::object || localName == LocalName::select ||
               localName == LocalName::template_;
    case Namespace::mathml:
        return localName == LocalName::mi || localName == LocalName::mo || localName == LocalName::mn ||
               localName == LocalName::ms || localName == LocalName::mtext || localName == LocalName::annotationXml;
    case Namespace::svg:
        return localName == LocalName::foreignObject || localName == LocalName::desc || localName == LocalName::title;
    default:
        return false;
    }
}

bool endsScope(const dom::Element& element, Scope scope) {
    switch (scope) {
    case Scope::normal:
        return endsNormalScope(element);
    case Scope::listItem:
        return endsNormalScope(element) || isHtml(element, LocalName::ol) || isHtml(element, LocalName::ul);
    case Scope::button:
        return endsNormalScope(element) || isHtml(element, LocalName::button);
    case Scope::table:
        return isHtml(element, LocalName::html) || isHtml(element, LocalName::table) ||
               isHtml(element, LocalName::template_);
    }
    return false;
}

} // namespace

void OpenElements::pop() {
    dom::Element& element = currentNode();
    elements.pop_back();
    finishParsingChildren(element);
}

void OpenElements::remove(dom::Element& element) {
    const auto found = std::ranges::find(elements, &element);
    if (found == elements.end()) {
        return;
    }
    // Step 1.
    elements.erase(found);
    // Step 2.
    finishParsingChildren(element);
}

std::size_t OpenElements::indexOf(const dom::Element& element) const {
    const auto found = std::ranges::find(elements, &element);
    if (found == elements.end()) {
        throw std::logic_error("OpenElements::indexOf: the element is not open");
    }
    return static_cast<std::size_t>(found - elements.begin());
}

void OpenElements::insert(std::size_t index, dom::Element& element) {
    if (index > elements.size()) {
        throw std::out_of_range("OpenElements::insert: past the end");
    }
    elements.insert(elements.begin() + static_cast<std::ptrdiff_t>(index), &element);
}

void OpenElements::removeAt(std::size_t index) {
    if (index >= elements.size()) {
        throw std::out_of_range("OpenElements::removeAt: past the end");
    }
    dom::Element& element = *elements.at(index);
    elements.erase(elements.begin() + static_cast<std::ptrdiff_t>(index));
    finishParsingChildren(element);
}

void finishParsingChildren(dom::Element& element) {
    // Step 1, processing internal resource links, comes with link elements. Step 2: the steps are the DOM's
    // (dom/element_steps.h), which keeps each element's steps in one place.
    dom::runChildrenParsedSteps(element);
}

bool OpenElements::contains(const dom::Element& element) const {
    return std::ranges::find(elements, &element) != elements.end();
}

bool OpenElements::containsHtml(LocalName localName) const {
    return std::ranges::any_of(elements, [&](const dom::Element* element) { return isHtml(*element, localName); });
}

// The spec's steps 1 to 4: from the current node up, a match wins and an element ending the scope fails. The html
// element ends every scope, so the walk always stops at the top.
template <typename Matches>
bool OpenElements::hasInScope(Matches matches, Scope scope) const {
    for (auto node = elements.rbegin(); node != elements.rend(); ++node) {
        if (matches(**node)) {
            return true;
        }
        if (endsScope(**node, scope)) {
            return false;
        }
    }
    return false;
}

bool OpenElements::hasInScope(LocalName localName, Scope scope) const {
    return hasInScope([&](const dom::Element& element) { return isHtml(element, localName); }, scope);
}

bool OpenElements::hasInScope(const dom::Element& target, Scope scope) const {
    return hasInScope([&](const dom::Element& element) { return &element == &target; }, scope);
}

bool OpenElements::hasHeadingInScope() const {
    return hasInScope(
        [](const dom::Element& element) {
            return element.namespaceUri() == Namespace::html && isHeadingName(element.localName());
        },
        Scope::normal);
}

template <typename Matches>
void OpenElements::popUntil(Matches matches) {
    while (!elements.empty()) {
        const bool found = matches(currentNode());
        pop();
        if (found) {
            return;
        }
    }
}

void OpenElements::popUntil(LocalName localName) {
    popUntil([&](const dom::Element& element) { return isHtml(element, localName); });
}

void OpenElements::popUntil(const dom::Element& target) {
    popUntil([&](const dom::Element& element) { return &element == &target; });
}

void OpenElements::popUntilHeading() {
    popUntil([](const dom::Element& element) {
        return element.namespaceUri() == Namespace::html && isHeadingName(element.localName());
    });
}

} // namespace html
