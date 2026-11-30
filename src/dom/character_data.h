#pragma once

#include "dom/node.h"

#include <string>
#include <string_view>
#include <utility>

namespace dom {

// https://dom.spec.whatwg.org/#interface-characterdata: the data Text, Comment and ProcessingInstruction share.
class CharacterData : public Node {
public:
    const std::u16string& data() const {
        return characters;
    }

    // https://dom.spec.whatwg.org/#dom-characterdata-appenddata: what the parser's "insert a character" does to the
    // Text it continues. Live ranges and mutation records come with JS.
    void appendData(std::u16string_view more) {
        characters += more;
    }

protected:
    CharacterData(NodeType type, Document& owner, std::u16string data)
        : Node(type, owner), characters(std::move(data)) {}

private:
    std::u16string characters;
};

// https://dom.spec.whatwg.org/#interface-text
class Text final : public CharacterData {
public:
    static constexpr NodeType classType = NodeType::text;

    Text(CreationKey, Document& owner, std::u16string data) : CharacterData(classType, owner, std::move(data)) {}
};

// https://dom.spec.whatwg.org/#interface-comment
class Comment final : public CharacterData {
public:
    static constexpr NodeType classType = NodeType::comment;

    Comment(CreationKey, Document& owner, std::u16string data) : CharacterData(classType, owner, std::move(data)) {}
};

// https://dom.spec.whatwg.org/#interface-processinginstruction
class ProcessingInstruction final : public CharacterData {
public:
    static constexpr NodeType classType = NodeType::processingInstruction;

    ProcessingInstruction(CreationKey, Document& owner, std::u16string target, std::u16string data)
        : CharacterData(classType, owner, std::move(data)), targetName(std::move(target)) {}

    const std::u16string& target() const {
        return targetName;
    }

private:
    std::u16string targetName;
};

} // namespace dom
