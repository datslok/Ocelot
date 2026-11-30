#pragma once

#include "dom/node.h"

#include <string>
#include <utility>

namespace dom {

// https://dom.spec.whatwg.org/#interface-documenttype: a DOCTYPE token's missing identifiers become empty strings
// (https://html.spec.whatwg.org/multipage/parsing.html#the-initial-insertion-mode).
class DocumentType final : public Node {
public:
    static constexpr NodeType classType = NodeType::documentType;

    DocumentType(CreationKey, Document& owner, std::u16string name, std::u16string publicId, std::u16string systemId)
        : Node(classType, owner), doctypeName(std::move(name)), publicIdentifier(std::move(publicId)),
          systemIdentifier(std::move(systemId)) {}

    const std::u16string& name() const {
        return doctypeName;
    }
    const std::u16string& publicId() const {
        return publicIdentifier;
    }
    const std::u16string& systemId() const {
        return systemIdentifier;
    }

private:
    std::u16string doctypeName;
    std::u16string publicIdentifier;
    std::u16string systemIdentifier;
};

} // namespace dom
