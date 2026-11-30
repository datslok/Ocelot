#pragma once

#include <optional>
#include <string>
#include <vector>

namespace html {

// https://html.spec.whatwg.org/multipage/parsing.html#tokenization: the tokenizer's output. The spec's intro lists six
// kinds; its processing instruction states create a seventh.
enum class TokenType { doctype, startTag, endTag, comment, character, processingInstruction, endOfFile };

struct Attribute {
    std::u16string name;
    std::u16string value;

    bool operator==(const Attribute&) const = default;
};

// A DOCTYPE token's fields: each string "missing" (no value), which is not the empty string, until set.
struct Doctype {
    std::optional<std::u16string> name;
    std::optional<std::u16string> publicIdentifier;
    std::optional<std::u16string> systemIdentifier;
    bool forceQuirks = false;
};

// One token; the tokenizer reuses its tokens, so their strings keep their memory from one tag to the next. Which
// fields mean something depends on type: name is a tag's name or a processing instruction's target; data is a
// comment's or a processing instruction's data, or a run of characters (adjacent character tokens joined).
struct Token {
    TokenType type = TokenType::endOfFile;
    std::u16string name;
    bool selfClosing = false;
    std::vector<Attribute> attributes;
    std::u16string data;
    Doctype doctype;

    // A new token of a type, as the spec creates one: every field empty, unset or missing.
    void reset(TokenType newType) {
        type = newType;
        name.clear();
        selfClosing = false;
        attributes.clear();
        data.clear();
        doctype = {};
    }
};

} // namespace html
