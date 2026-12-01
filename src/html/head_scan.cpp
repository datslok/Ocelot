#include "html/head_scan.h"

#include "base/ascii.h"
#include "base/utf8.h"
#include "dom/local_name_table.h"
#include "encoding/get_encoding.h"
#include "html/element_categories.h"
#include "html/encoding_sniffing.h"
#include "html/meta_charset.h"
#include "html/tokenizer.h"

#include <algorithm>
#include <string>

namespace html {

namespace {

using dom::LocalName;
using encoding::Encoding;

// A tag name the known names lack: the first id past them, which only a document's own table would give out.
constexpr LocalName otherName = static_cast<LocalName>(dom::knownLocalNameCount);

// The bytes go to the tokenizer a piece at a time, so memory grows with the text it has not consumed, not the page.
constexpr std::size_t chunkLength = 1024;

// The tokenizer counts offsets after CR LF became one LF; the limit counts the page's bytes, as the browsers do (WPT's
// after-head-*-crlf tests). Asked in increasing order, so the whole scan walks each byte once.
class ByteOffsets {
public:
    explicit ByteOffsets(std::span<const std::uint8_t> bytes) : bytes(bytes) {}

    std::size_t of(std::size_t textOffset) {
        while (textPosition < textOffset && bytePosition < bytes.size()) {
            const bool crlf =
                bytes[bytePosition] == '\r' && bytePosition + 1 < bytes.size() && bytes[bytePosition + 1] == '\n';
            bytePosition += crlf ? 2 : 1;
            ++textPosition;
        }
        return bytePosition;
    }

private:
    std::span<const std::uint8_t> bytes;
    std::size_t textPosition = 0;
    std::size_t bytePosition = 0;
};

const std::u16string* attributeValue(const Token& tag, std::u16string_view name) {
    const auto found = std::ranges::find(tag.attributes, name, &Attribute::name);
    return found == tag.attributes.end() ? nullptr : &found->value;
}

// https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-inhead, a start tag "meta": its charset when that
// names an encoding, otherwise http-equiv Content-Type's content. Labels are ASCII, so a value with a character past
// it (a character reference's) names none.
std::optional<Encoding> declaredEncoding(const Token& meta) {
    if (const std::u16string* charset = attributeValue(meta, u"charset")) {
        if (const std::optional<Encoding> found = encoding::getEncoding(base::encodeUtf8(*charset))) {
            return found;
        }
    }
    const std::u16string* httpEquiv = attributeValue(meta, u"http-equiv");
    const std::u16string* content = attributeValue(meta, u"content");
    if (httpEquiv == nullptr || content == nullptr || !base::equalsIgnoringAsciiCase(*httpEquiv, u"content-type")) {
        return std::nullopt;
    }
    return extractEncodingFromMeta(base::encodeUtf8(*content));
}

// https://html.spec.whatwg.org/multipage/parsing.html#change-the-encoding, steps 2 and 3, as the prescan maps them
// too: a page declaring UTF-16 in ASCII bytes is not in it.
Encoding usableEncoding(Encoding declared) {
    if (declared == Encoding::utf16be || declared == Encoding::utf16le) {
        return Encoding::utf8;
    }
    if (declared == Encoding::xUserDefined) {
        return Encoding::windows1252;
    }
    return declared;
}

// https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-inhead: the start tags the tree builder handles
// in the head, staying there. Template it handles there too, but a template ends the scan (#6962), as leaving does.
bool keepsHeadOpen(LocalName name) {
    switch (name) {
    case LocalName::html:
    case LocalName::head:
    case LocalName::base:
    case LocalName::basefont:
    case LocalName::bgsound:
    case LocalName::link:
    case LocalName::meta:
    case LocalName::noframes:
    case LocalName::noscript:
    case LocalName::script:
    case LocalName::style:
    case LocalName::title:
        return true;
    default:
        return false;
    }
}

// https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-inheadnoscript: the start tags handled inside a
// noscript in the head (scripting off); any other but head and noscript leaves it for the head's rules.
bool keepsHeadNoscriptOpen(LocalName name) {
    switch (name) {
    case LocalName::html:
    case LocalName::basefont:
    case LocalName::bgsound:
    case LocalName::link:
    case LocalName::meta:
    case LocalName::noframes:
    case LocalName::style:
        return true;
    default:
        return false;
    }
}

// The end tags that have the tree builder leave the head ("before head" and "in head"); it ignores any other there.
bool endsHead(LocalName name) {
    return name == LocalName::head || name == LocalName::body || name == LocalName::html || name == LocalName::br;
}

bool isAllWhitespace(std::u16string_view text) {
    return std::ranges::all_of(text, [](char16_t unit) { return base::isAsciiWhitespace(char32_t{unit}); });
}

// What the tree builder would be doing, as far as the scan needs it. Foreign content is not followed (an SVG style
// reads as RAWTEXT here, data there), as in Ladybird's scanner.
class HeadScanner {
public:
    HeadScanner(std::span<const std::uint8_t> bytes, bool scripting)
        : bytes(bytes), offsets(bytes), scripting(scripting) {}

    std::optional<Encoding> run();

private:
    void feed();
    // The meta's encoding when it declares one; otherwise follows the tree builder through the tag.
    std::optional<Encoding> startTag(const Token& tag);
    void endTag(const Token& tag);

    std::span<const std::uint8_t> bytes;
    std::size_t fed = 0;
    ByteOffsets offsets;
    bool scripting;
    Tokenizer tokenizer;
    // Only the known names matter (find, never intern): any other is a tag the head cannot hold.
    dom::LocalNameTable names;
    // In an element whose contents the tokenizer reads as text, up to its end tag.
    bool inTextElement = false;
    // Past a plaintext start tag, where the tokenizer reads everything after as text.
    bool inPlaintext = false;
    // In a noscript in the head with scripting off: the "in head noscript" insertion mode.
    bool inHeadNoscript = false;
    // In the frameset modes, which ignore a meta.
    bool inFrameset = false;
    // Out of the head, or in a template: past the first 1024 bytes, the scan is over.
    bool headEnded = false;
};

void HeadScanner::feed() {
    if (fed == bytes.size()) {
        tokenizer.closeInput();
        return;
    }
    // Each byte its own code unit (Latin-1): markup is ASCII, which every encoding a meta can name reads alike.
    const std::span<const std::uint8_t> chunk = bytes.subspan(fed, std::min(chunkLength, bytes.size() - fed));
    tokenizer.appendInput(std::u16string(chunk.begin(), chunk.end()));
    fed += chunk.size();
}

std::optional<Encoding> HeadScanner::run() {
    while (true) {
        const Token* token = tokenizer.nextToken();
        if (token == nullptr) {
            feed();
            continue;
        }
        switch (token->type) {
        case TokenType::startTag:
        case TokenType::endTag:
            // Every tag starting in the first 1024 bytes counts, as in Blink, WebKit and Ladybird (WPT's
            // after-head-in-1kb and after-head-after-1kb).
            if (headEnded && offsets.of(tokenizer.tagStartOffset()) >= prescanLength) {
                return std::nullopt;
            }
            if (token->type == TokenType::endTag) {
                endTag(*token);
            } else if (const std::optional<Encoding> found = startTag(*token)) {
                return usableEncoding(*found);
            }
            break;
        case TokenType::character:
            // Text other than spaces has the tree builder leave the head, unless it is an element's contents.
            if (!inTextElement && !isAllWhitespace(token->data)) {
                headEnded = true;
            }
            break;
        case TokenType::endOfFile:
            return std::nullopt;
        default:
            break;
        }
        // No tag follows PLAINTEXT's start: the rest of the page would be scanned for nothing.
        if (inPlaintext) {
            return std::nullopt;
        }
    }
}

std::optional<Encoding> HeadScanner::startTag(const Token& tag) {
    const LocalName name = names.find(tag.name).value_or(otherName);
    if (name == LocalName::meta && !inFrameset) {
        if (const std::optional<Encoding> found = declaredEncoding(tag)) {
            return found;
        }
    }
    if (name == LocalName::frameset) {
        inFrameset = true;
    }
    if (const State contents = contentStateFor(name, scripting); contents != State::data) {
        tokenizer.switchTo(contents);
        inTextElement = true;
        inPlaintext = contents == State::plaintext;
    }
    if (inHeadNoscript && name != LocalName::head && name != LocalName::noscript) {
        // Anything else leaves the noscript and is handled by the head's rules.
        inHeadNoscript = keepsHeadNoscriptOpen(name);
    } else if (name == LocalName::noscript && !scripting && !headEnded) {
        inHeadNoscript = true;
    }
    if (!inHeadNoscript && !keepsHeadOpen(name)) {
        headEnded = true;
    }
    return std::nullopt;
}

void HeadScanner::endTag(const Token& tag) {
    // In a text element, the tokenizer emits no end tag but its own.
    inTextElement = false;
    const LocalName name = names.find(tag.name).value_or(otherName);
    if (inHeadNoscript) {
        // In head noscript: its end tag goes back to the head, </br> leaves both, any other is ignored.
        if (name == LocalName::noscript) {
            inHeadNoscript = false;
        } else if (name == LocalName::br) {
            inHeadNoscript = false;
            headEnded = true;
        }
        return;
    }
    if (endsHead(name)) {
        headEnded = true;
    }
}

} // namespace

std::optional<Encoding> scanHeadForEncoding(std::span<const std::uint8_t> bytes, bool scripting) {
    return HeadScanner(bytes, scripting).run();
}

} // namespace html
