#include "dom/clone.h"

#include "dom/document.h"

#include <stdexcept>
#include <vector>

namespace dom {

namespace {

// The same name in to's table: an id from one document's table means another name, or none, in another's.
LocalName translate(LocalName name, const LocalNameTable& from, LocalNameTable& to) {
    return &from == &to ? name : to.intern(from.text(name));
}

// https://dom.spec.whatwg.org/#clone-a-single-node: steps 2, 4, 5 and 8 (step 3, a document, is refused by clone).
Node& cloneSingleNode(const Node& node, Document& document) {
    const LocalNameTable& from = node.nodeDocument().localNames();
    LocalNameTable& to = document.localNames();
    if (const Element* element = node.as<Element>()) {
        Element& copy = document.createElement(element->namespaceUri(), translate(element->localName(), from, to));
        for (const Attribute& attribute : element->attributes()) {
            copy.appendAttribute({
                .namespaceUri = attribute.namespaceUri,
                .prefix = attribute.prefix ? std::optional(translate(*attribute.prefix, from, to)) : std::nullopt,
                .localName = translate(attribute.localName, from, to),
                .value = attribute.value,
            });
        }
        return copy;
    }
    if (const Text* text = node.as<Text>()) {
        return document.createText(text->data());
    }
    if (const Comment* comment = node.as<Comment>()) {
        return document.createComment(comment->data());
    }
    if (const ProcessingInstruction* instruction = node.as<ProcessingInstruction>()) {
        return document.createProcessingInstruction(instruction->target(), instruction->data());
    }
    if (const DocumentType* doctype = node.as<DocumentType>()) {
        return document.createDocumentType(doctype->name(), doctype->publicId(), doctype->systemId());
    }
    if (node.nodeType() == NodeType::documentFragment) {
        return document.createDocumentFragment();
    }
    throw std::logic_error("clone: a document is not cloned");
}

// A node still to copy: its source, the document its copy belongs to, and the copy's parent, if any.
struct PendingCopy {
    const Node* source;
    Document* document;
    Node* parent;
};

// Pushed last to first, so the first comes off the stack first: the copies are made in tree order.
void pushChildren(const Node& source, Document& document, Node& parent, std::vector<PendingCopy>& pending) {
    for (const Node* child = source.lastChild(); child != nullptr; child = child->previousSibling()) {
        pending.push_back({.source = child, .document = &document, .parent = &parent});
    }
}

} // namespace

Node& clone(const Node& node, Document& document, bool subtree, Node* parent) {
    Node* first = nullptr;
    std::vector<PendingCopy> pending{{.source = &node, .document = &document, .parent = parent}};
    while (!pending.empty()) {
        const PendingCopy next = pending.back();
        pending.pop_back();
        // Step 2.
        Node& copy = cloneSingleNode(*next.source, *next.document);
        if (first == nullptr) {
            first = &copy;
        }
        // Step 4.
        if (next.parent != nullptr) {
            append(copy, *next.parent);
        }
        if (!subtree) {
            continue;
        }
        // Step 5.3: the children, after step 3's cloning steps below, as they come off the stack first.
        pushChildren(*next.source, *next.document, copy, pending);
        // Step 3, the template's cloning steps
        // (https://html.spec.whatwg.org/multipage/scripting.html#the-template-element): its contents' children are
        // copied into the copy's contents, by the contents' own document.
        const Element* sourceElement = next.source->as<Element>();
        if (const DocumentFragment* contents =
                sourceElement != nullptr ? sourceElement->nodeDocument().templateContents(*sourceElement) : nullptr) {
            DocumentFragment& copiedContents = *copy.nodeDocument().templateContents(*copy.as<Element>());
            pushChildren(*contents, copiedContents.nodeDocument(), copiedContents, pending);
        }
    }
    return *first;
}

} // namespace dom
