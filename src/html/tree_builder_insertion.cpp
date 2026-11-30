#include "html/tree_builder.h"

#include "html/foreign_names.h"

#include "html/element_categories.h"

// https://html.spec.whatwg.org/multipage/parsing.html#creating-and-inserting-nodes. The spec's steps for the
// sanitizer, custom elements, speculative parsing, the invalid reference child steps (streaming) and fragment parser
// aborts are left out: none of them exists before JS, so each would do nothing.

namespace html {

bool TreeBuilder::isDocumentWithElementChild(const dom::Node& node) {
    if (node.nodeType() != dom::NodeType::document) {
        return false;
    }
    for (const dom::Node* child = node.firstChild(); child != nullptr; child = child->nextSibling()) {
        if (child->nodeType() == dom::NodeType::element) {
            return true;
        }
    }
    return false;
}

TreeBuilder::InsertionLocation TreeBuilder::appropriatePlaceForInserting(dom::Node* overrideTarget) const {
    // Steps 1 to 3.
    const InsertionLocation location = fosterParentingTarget(overrideTarget);
    // Steps 4 to 6: into a template is into its contents. Steps 7 and 8, a template's insertion target, belong to
    // content patching (<template for>), which comes with the shadow DOM (ROADMAP.md, phase 7).
    const dom::Element* element = location.parent->as<dom::Element>();
    if (element == nullptr || !isHtml(*element, dom::LocalName::template_)) {
        return location;
    }
    return {.parent = element->nodeDocument().templateContents(*element), .referenceChild = nullptr};
}

// Steps 1 to 3 of the appropriate place for inserting a node: the target, or with foster parenting into a table, the
// place before the table.
TreeBuilder::InsertionLocation TreeBuilder::fosterParentingTarget(dom::Node* overrideTarget) const {
    // Steps 1 and 2.
    dom::Node* targetParent = overrideTarget != nullptr ? overrideTarget : &openElements.currentNode();
    // Step 3: misnested content in a table goes before the table instead.
    const dom::Element* targetElement = targetParent->as<dom::Element>();
    if (!fosterParenting || targetElement == nullptr || !causesFosterParenting(*targetElement)) {
        return {.parent = targetParent, .referenceChild = nullptr};
    }
    // Steps 3.1 and 3.2.
    std::size_t index = openElements.size();
    while (index > 0 && !isHtml(openElements.at(index - 1), dom::LocalName::template_) &&
           !isHtml(openElements.at(index - 1), dom::LocalName::table)) {
        --index;
    }
    if (index == 0) {
        return {.parent = &openElements.at(0), .referenceChild = nullptr};
    }
    // Steps 3.3 to 3.5.
    dom::Element& lastTemplateOrTable = openElements.at(index - 1);
    if (isHtml(lastTemplateOrTable, dom::LocalName::template_)) {
        return {.parent = &lastTemplateOrTable, .referenceChild = nullptr};
    }
    if (lastTemplateOrTable.parent() != nullptr) {
        return {.parent = lastTemplateOrTable.parent(), .referenceChild = &lastTemplateOrTable};
    }
    return {.parent = &openElements.at(index - 2), .referenceChild = nullptr};
}

// The appropriate place is computed only when no location is given, since it reads the current node, and the stack
// of open elements is empty before the html element.
TreeBuilder::InsertionLocation TreeBuilder::adjustedInsertionLocation(std::optional<InsertionLocation> location) const {
    // Steps 1 to 3.
    const InsertionLocation place = location ? *location : appropriatePlaceForInserting();
    if (!insertionTargetRedirection || place.parent != insertionTargetRedirection->from) {
        return place;
    }
    // Steps 4 to 7. The root's entry points to the fragment with no reference child, so step 6 has nothing to check.
    return insertionTargetRedirection->to;
}

// Blink's rule (html_construction_site.cc, AttachLater): more than maximumDepth elements below the root, not foster
// parented, and a parent's parent to go to. Text is not limited: it stays in the element it was written in.
TreeBuilder::InsertionLocation TreeBuilder::limitDepth(InsertionLocation location, std::size_t stackDepth) const {
    if (stackDepth <= maximumDepth + 1 || location.parent->parent() == nullptr) {
        return location;
    }
    if (fosterParenting && causesFosterParenting(openElements.currentNode())) {
        return location;
    }
    return {.parent = location.parent->parent(), .referenceChild = nullptr};
}

// https://html.spec.whatwg.org/multipage/parsing.html#create-an-element-for-the-token: steps 2 and 6 (the document:
// the adjusted parent's, so an element bound for the fragment parser's root is made in the fragment's document), 7
// (the local name), 12 (the attributes, every one kept) and 18 (creating the element), then 24 (appending the
// attributes). The xmlns checks (step 26) are parse errors only; resetting (27) and form association (28) come with
// forms.
dom::Element& TreeBuilder::createElementForToken(dom::LocalName localName, Attributes attributes,
                                                 dom::Namespace namespaceUri, dom::Node& intendedParent) {
    dom::Document& owner =
        adjustedInsertionLocation(InsertionLocation{.parent = &intendedParent, .referenceChild = nullptr})
            .parent->nodeDocument();
    dom::Element& element = owner.createElement(namespaceUri, localName);
    for (const Attribute& attribute : attributes) {
        element.appendAttribute(attributeFor(attribute, namespaceUri, owner.localNames()));
    }
    return element;
}

// A token's attribute as its element keeps it. For an SVG or MathML element, the spec's adjustments, which it makes on
// the token before inserting a foreign element: adjust SVG or MathML attributes, by the element's namespace (in
// foreign content the adjusted current node's, which the element takes), then adjust foreign attributes; no name is
// in both tables, so looking at the foreign one first gives the same answer. Made here, as the names are interned, so
// the token is never copied.
dom::Attribute TreeBuilder::attributeFor(const Attribute& attribute, dom::Namespace namespaceUri,
                                         dom::LocalNameTable& names) {
    if (namespaceUri != dom::Namespace::svg && namespaceUri != dom::Namespace::mathml) {
        return {.localName = names.intern(attribute.name), .value = attribute.value};
    }
    if (const std::optional<ForeignAttributeName> foreign = adjustedForeignAttributeName(attribute.name)) {
        return {.namespaceUri = foreign->namespaceUri,
                .prefix = foreign->prefix,
                .localName = foreign->localName,
                .value = attribute.value};
    }
    const std::optional<dom::LocalName> adjusted = namespaceUri == dom::Namespace::svg
                                                       ? adjustedSvgAttributeName(attribute.name)
                                                       : adjustedMathmlAttributeName(attribute.name);
    return {.localName = adjusted ? *adjusted : names.intern(attribute.name), .value = attribute.value};
}

// https://html.spec.whatwg.org/multipage/parsing.html#insert-an-element-at-the-adjusted-insertion-location
void TreeBuilder::insertElementAt(dom::Element& element, std::optional<InsertionLocation> overrideLocation) {
    // Step 1. Blink counts the stack with the element on it, as it pushes before inserting; a template is pushed
    // already.
    const bool pushed = !openElements.empty() && &openElements.currentNode() == &element;
    const auto [targetParent, referenceChild] =
        limitDepth(adjustedInsertionLocation(overrideLocation), openElements.size() + (pushed ? 0 : 1));
    // Step 2. Only scripts can make element an ancestor of targetParent, so that check waits for JS.
    if (element.parent() != nullptr || isDocumentWithElementChild(*targetParent)) {
        return;
    }
    // Step 4.
    if (referenceChild != nullptr && referenceChild->parent() != targetParent) {
        return;
    }
    // Step 7.
    dom::insert(element, *targetParent, referenceChild);
}

// https://html.spec.whatwg.org/multipage/parsing.html#insert-a-foreign-element
dom::Element& TreeBuilder::insertForeignElement(dom::LocalName localName, Attributes attributes,
                                                dom::Namespace namespaceUri) {
    // Steps 1 to 5.
    flushPendingText();
    dom::Element& element =
        createElementForToken(localName, attributes, namespaceUri, *appropriatePlaceForInserting().parent);
    insertElementAt(element);
    openElements.push(element);
    return element;
}

// https://html.spec.whatwg.org/multipage/parsing.html#insert-an-html-element
dom::Element& TreeBuilder::insertHtmlElement(dom::LocalName localName, Attributes attributes) {
    return insertForeignElement(localName, attributes, dom::Namespace::html);
}

// https://html.spec.whatwg.org/multipage/parsing.html#insert-a-character, for a run of characters at once: the
// spec's steps for each character append to the same pending text, as long as the location stays the same.
void TreeBuilder::insertCharacters(std::u16string_view data) {
    // Steps 2 to 4.
    if (data.empty()) {
        return;
    }
    const InsertionLocation location = adjustedInsertionLocation();
    if (pendingText && pendingText->location != location) {
        flushPendingText();
    }
    // Steps 5 to 7: a Document takes no Text child.
    if (location.parent->nodeType() == dom::NodeType::document) {
        return;
    }
    if (location.referenceChild != nullptr && location.referenceChild->parent() != location.parent) {
        return;
    }
    // Steps 8 and 9.
    if (!pendingText) {
        pendingText = PendingText{.location = location, .data = std::u16string(data)};
    } else {
        pendingText->data += data;
    }
}

// https://html.spec.whatwg.org/multipage/parsing.html#flush-pending-text
void TreeBuilder::flushPendingText() {
    // Steps 1 to 4.
    if (!pendingText) {
        return;
    }
    PendingText pending = std::move(*pendingText);
    pendingText.reset();
    const auto [targetParent, referenceChild] = pending.location;
    // Steps 5 and 6.
    dom::Node* previousSibling =
        referenceChild != nullptr ? referenceChild->previousSibling() : targetParent->lastChild();
    if (auto* previousText = previousSibling != nullptr ? previousSibling->as<dom::Text>() : nullptr) {
        previousText->appendData(pending.data);
        return;
    }
    dom::insert(targetParent->nodeDocument().createText(std::move(pending.data)), *targetParent, referenceChild);
}

// https://html.spec.whatwg.org/multipage/parsing.html#insert-a-comment
void TreeBuilder::insertComment(const Token& token, std::optional<InsertionLocation> location) {
    // Steps 2 to 6.
    const auto [targetParent, referenceChild] = limitDepth(adjustedInsertionLocation(location), openElements.size());
    if (referenceChild != nullptr && referenceChild->parent() != targetParent) {
        return;
    }
    dom::insert(targetParent->nodeDocument().createComment(token.data), *targetParent, referenceChild);
}

// https://html.spec.whatwg.org/multipage/parsing.html#insert-a-processing-instruction
void TreeBuilder::insertProcessingInstruction(const Token& token, std::optional<InsertionLocation> location) {
    // Steps 1 and 3 to 7.
    const auto [targetParent, referenceChild] = adjustedInsertionLocation(location);
    if (referenceChild != nullptr && referenceChild->parent() != targetParent) {
        return;
    }
    dom::insert(targetParent->nodeDocument().createProcessingInstruction(token.name, token.data), *targetParent,
                referenceChild);
}

// In body's html and body start tags: "If element does not have an attribute whose name is attribute's name, then
// add attribute's name and its corresponding value to element."
void TreeBuilder::appendMissingAttributes(dom::Element& element, Attributes attributes) {
    for (const Attribute& attribute : attributes) {
        const dom::LocalName name = document.localNames().intern(attribute.name);
        if (element.findAttribute(dom::Namespace::none, name) == nullptr) {
            element.appendAttribute({.localName = name, .value = attribute.value});
        }
    }
}

} // namespace html
