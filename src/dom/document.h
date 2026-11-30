#pragma once

#include "dom/character_data.h"
#include "dom/document_fragment.h"
#include "dom/document_type.h"
#include "dom/element.h"
#include "dom/local_name_table.h"
#include "dom/namespace.h"
#include "dom/node.h"
#include "dom/node_pool.h"

#include <cstdint>
#include <string>
#include <utility>

namespace dom {

// https://dom.spec.whatwg.org/#concept-document-mode
enum class DocumentMode : std::uint8_t { noQuirks, quirks, limitedQuirks };

// https://dom.spec.whatwg.org/#interface-document: the tree's root, and the one factory of its nodes, which it owns
// and frees all at once with itself (docs/architecture/dom.md). It never moves, since every node points to it.
class Document final : public Node {
public:
    static constexpr NodeType classType = NodeType::document;

    Document() : Node(classType, *this) {}
    Document(const Document&) = delete;
    Document& operator=(const Document&) = delete;

    DocumentMode mode() const {
        return documentMode;
    }
    void setMode(DocumentMode mode) {
        documentMode = mode;
    }

    LocalNameTable& localNames() {
        return names;
    }
    const LocalNameTable& localNames() const {
        return names;
    }

    // https://dom.spec.whatwg.org/#concept-create-element without custom elements, which come with JS; an element's
    // interface (HTMLDivElement and the rest) comes with the bindings.
    Element& createElement(Namespace namespaceUri, LocalName localName) {
        return elements.make(CreationKey(), *this, namespaceUri, localName);
    }
    Text& createText(std::u16string data) {
        return texts.make(CreationKey(), *this, std::move(data));
    }
    Comment& createComment(std::u16string data) {
        return comments.make(CreationKey(), *this, std::move(data));
    }
    ProcessingInstruction& createProcessingInstruction(std::u16string target, std::u16string data) {
        return processingInstructions.make(CreationKey(), *this, std::move(target), std::move(data));
    }
    DocumentType& createDocumentType(std::u16string name, std::u16string publicId, std::u16string systemId) {
        return documentTypes.make(CreationKey(), *this, std::move(name), std::move(publicId), std::move(systemId));
    }
    DocumentFragment& createDocumentFragment() {
        return fragments.make(CreationKey(), *this);
    }

private:
    DocumentMode documentMode = DocumentMode::noQuirks;
    LocalNameTable names;
    NodePool<Element> elements;
    NodePool<Text> texts;
    NodePool<Comment> comments;
    NodePool<ProcessingInstruction> processingInstructions;
    NodePool<DocumentType> documentTypes;
    NodePool<DocumentFragment> fragments;
};

} // namespace dom
