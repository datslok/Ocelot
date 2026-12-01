#include "html/prescan.h"

#include "base/ascii.h"
#include "encoding/get_encoding.h"
#include "html/meta_charset.h"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace html {

namespace {

using encoding::Encoding;

// TAB, LF, FF, CR and SPACE: the bytes the prescan reads as space between attributes.
bool isSpaceByte(std::uint8_t byte) {
    return base::isAsciiWhitespace(static_cast<char>(byte));
}

bool isAsciiLetter(std::uint8_t byte) {
    return (byte >= 'A' && byte <= 'Z') || (byte >= 'a' && byte <= 'z');
}

// "Append the code point b + 0x20" for A to Z, the byte itself otherwise: only ASCII bytes can name an encoding.
char lowered(std::uint8_t byte) {
    return base::asciiLower(static_cast<char>(byte));
}

// The processing step's last changes: a document declaring UTF-16 in ASCII bytes cannot be UTF-16, so UTF-8; and
// x-user-defined becomes windows-1252.
Encoding usableForMeta(Encoding encoding) {
    if (encoding == Encoding::utf16be || encoding == Encoding::utf16le) {
        return Encoding::utf8;
    }
    if (encoding == Encoding::xUserDefined) {
        return Encoding::windows1252;
    }
    return encoding;
}

struct Attribute {
    std::string name;
    std::string value;
};

// The prescan's loop over the bytes. Running out of bytes anywhere is the spec's abort, which prescan() turns into
// "get an XML encoding": every read checks outOfBytes() first, and ranOut stays set once it happens.
class Prescanner {
public:
    explicit Prescanner(std::span<const std::uint8_t> bytes) : bytes(bytes) {}

    // The encoding found, or nothing when the bytes ran out first.
    std::optional<Encoding> run();

private:
    bool outOfBytes() {
        if (position >= bytes.size()) {
            ranOut = true;
        }
        return ranOut;
    }

    std::uint8_t current() const {
        return bytes[position];
    }

    std::size_t bytesLeft() const {
        return bytes.size() - position;
    }

    bool startsWith(std::initializer_list<std::uint8_t> sequence) const;
    bool atMetaTag() const;
    bool atTagName() const;

    void skipComment();
    void skipToClosingBracket();
    void skipToTagNameEnd();
    std::optional<Encoding> readMeta();
    std::optional<Attribute> getAttribute();
    void readValue(Attribute& attribute);
    void skipSpaces();

    std::span<const std::uint8_t> bytes;
    std::size_t position = 0;
    bool ranOut = false;
};

bool Prescanner::startsWith(std::initializer_list<std::uint8_t> sequence) const {
    return bytesLeft() >= sequence.size() && std::ranges::equal(sequence, bytes.subspan(position, sequence.size()));
}

// "<meta" in any ASCII case, then TAB, LF, FF, CR, SPACE or '/'.
bool Prescanner::atMetaTag() const {
    constexpr std::string_view meta = "<meta";
    if (bytesLeft() <= meta.size()) {
        return false;
    }
    for (std::size_t index = 0; index < meta.size(); ++index) {
        if (lowered(bytes[position + index]) != meta[index]) {
            return false;
        }
    }
    const std::uint8_t after = bytes[position + meta.size()];
    return isSpaceByte(after) || after == '/';
}

// '<', maybe '/', then an ASCII letter.
bool Prescanner::atTagName() const {
    if (!startsWith({'<'})) {
        return false;
    }
    std::size_t at = position + 1;
    if (at < bytes.size() && bytes[at] == '/') {
        ++at;
    }
    return at < bytes.size() && isAsciiLetter(bytes[at]);
}

std::optional<Encoding> Prescanner::run() {
    // Step 1: position at the first byte. Step 2: UTF-16 XML declarations.
    if (const std::optional<Encoding> utf16 = getUtf16XmlDeclarationEncoding(bytes)) {
        return utf16;
    }
    // Step 3, "loop", until the bytes run out.
    while (!outOfBytes()) {
        if (startsWith({'<', '!', '-', '-'})) {
            skipComment();
        } else if (atMetaTag()) {
            if (const std::optional<Encoding> found = readMeta()) {
                return found;
            }
        } else if (atTagName()) {
            // Any other tag: past its name, then every attribute it has.
            skipToTagNameEnd();
            while (!ranOut && getAttribute()) {
            }
        } else if (startsWith({'<', '!'}) || startsWith({'<', '/'}) || startsWith({'<', '?'})) {
            skipToClosingBracket();
        }
        // Any other byte: nothing to do with it. Step 4, "next byte".
        if (ranOut) {
            return std::nullopt;
        }
        ++position;
    }
    return std::nullopt;
}

// To the first '>' after the '<' that ends "-->"; its two dashes may be those of "<!--", so "<!-->" ends at once.
void Prescanner::skipComment() {
    for (std::size_t at = position + 4; at < bytes.size(); ++at) {
        if (bytes[at] == '>' && bytes[at - 1] == '-' && bytes[at - 2] == '-') {
            position = at;
            return;
        }
    }
    position = bytes.size();
    outOfBytes();
}

// To the first '>' after the '<'.
void Prescanner::skipToClosingBracket() {
    ++position;
    while (!outOfBytes() && current() != '>') {
        ++position;
    }
}

// To the next TAB, LF, FF, CR, SPACE or '>'.
void Prescanner::skipToTagNameEnd() {
    while (!outOfBytes() && !isSpaceByte(current()) && current() != '>') {
        ++position;
    }
}

// The steps for "<meta": its attributes, then "processing". Nothing means go on to the next byte, or that the bytes
// ran out (ranOut says which).
std::optional<Encoding> Prescanner::readMeta() {
    // Step 1: to the space or slash after "<meta". Steps 2 to 5.
    position += 5;
    std::vector<std::string> attributeList;
    bool gotPragma = false;
    std::optional<bool> needPragma;
    // The spec's charset is null, failure or an encoding: charsetSet false is null, then charset empty is failure.
    bool charsetSet = false;
    std::optional<Encoding> charset;

    // Steps 6 to 10, "attributes": a name seen before is passed over.
    while (const std::optional<Attribute> attribute = getAttribute()) {
        if (std::ranges::find(attributeList, attribute->name) != attributeList.end()) {
            continue;
        }
        attributeList.push_back(attribute->name);
        if (attribute->name == "http-equiv") {
            gotPragma = gotPragma || attribute->value == "content-type";
        } else if (attribute->name == "content") {
            const std::optional<Encoding> found = extractEncodingFromMeta(attribute->value);
            if (found && !charsetSet) {
                charsetSet = true;
                charset = found;
                needPragma = true;
            }
        } else if (attribute->name == "charset") {
            charsetSet = true;
            charset = encoding::getEncoding(attribute->value);
            needPragma = false;
        }
    }
    if (ranOut) {
        return std::nullopt;
    }
    // Steps 11 to 13, "processing": no charset attribute, a content one without http-equiv, or failure, go on.
    if (!needPragma || (*needPragma && !gotPragma) || !charset) {
        return std::nullopt;
    }
    // Steps 14 to 16.
    return usableForMeta(*charset);
}

// https://html.spec.whatwg.org/multipage/parsing.html#concept-get-attributes-when-sniffing. Nothing when there is no
// attribute (a '>' comes first) or the bytes ran out.
std::optional<Attribute> Prescanner::getAttribute() {
    // Step 1: past spaces and slashes.
    while (!outOfBytes() && (isSpaceByte(current()) || current() == '/')) {
        ++position;
    }
    // Step 2.
    if (ranOut || current() == '>') {
        return std::nullopt;
    }
    // Steps 3 to 5: the name, lowered, up to '=', a space, '/' or '>'. An '=' first is part of the name.
    Attribute attribute;
    while (!outOfBytes()) {
        const std::uint8_t byte = current();
        if (byte == '=' && !attribute.name.empty()) {
            ++position;
            readValue(attribute);
            return ranOut ? std::nullopt : std::optional(attribute);
        }
        if (isSpaceByte(byte)) {
            break;
        }
        if (byte == '/' || byte == '>') {
            return attribute;
        }
        attribute.name += lowered(byte);
        ++position;
    }
    // Steps 6 to 8, "spaces": an '=' after them starts the value; anything else ends a name without one.
    skipSpaces();
    if (ranOut) {
        return std::nullopt;
    }
    if (current() != '=') {
        return attribute;
    }
    ++position;
    readValue(attribute);
    return ranOut ? std::nullopt : std::optional(attribute);
}

// Steps 9 to 12, "value": quoted up to the same quote, or unquoted up to a space or '>'; lowered either way.
void Prescanner::readValue(Attribute& attribute) {
    skipSpaces();
    if (ranOut) {
        return;
    }
    const std::uint8_t first = current();
    if (first == '"' || first == '\'') {
        // "Quote loop".
        while (true) {
            ++position;
            if (outOfBytes()) {
                return;
            }
            if (current() == first) {
                ++position;
                return;
            }
            attribute.value += lowered(current());
        }
    }
    if (first == '>') {
        return;
    }
    attribute.value += lowered(first);
    ++position;
    while (!outOfBytes()) {
        if (isSpaceByte(current()) || current() == '>') {
            return;
        }
        attribute.value += lowered(current());
        ++position;
    }
}

void Prescanner::skipSpaces() {
    while (!outOfBytes() && isSpaceByte(current())) {
        ++position;
    }
}

std::size_t skipSpaceAndControls(std::string_view text, std::size_t position) {
    while (position < text.size() && static_cast<std::uint8_t>(text[position]) <= 0x20) {
        ++position;
    }
    return position;
}

} // namespace

std::optional<Encoding> prescan(std::span<const std::uint8_t> bytes) {
    Prescanner prescanner(bytes);
    if (const std::optional<Encoding> found = prescanner.run()) {
        return found;
    }
    // Aborted: the bytes ran out without an encoding.
    return getXmlEncoding(bytes);
}

std::optional<Encoding> getUtf16XmlDeclarationEncoding(std::span<const std::uint8_t> bytes) {
    constexpr std::array<std::uint8_t, 6> littleEndian = {0x3C, 0x00, 0x3F, 0x00, 0x78, 0x00};
    constexpr std::array<std::uint8_t, 6> bigEndian = {0x00, 0x3C, 0x00, 0x3F, 0x00, 0x78};
    if (std::ranges::starts_with(bytes, littleEndian)) {
        return Encoding::utf16le;
    }
    if (std::ranges::starts_with(bytes, bigEndian)) {
        return Encoding::utf16be;
    }
    return std::nullopt;
}

std::optional<Encoding> getXmlEncoding(std::span<const std::uint8_t> bytes) {
    constexpr std::string_view declarationStart = "<?xml";
    constexpr std::string_view encodingWord = "encoding";
    // Read as chars, each byte its own value: the spec's isomorphic decode.
    const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());

    // Steps 1 and 2.
    if (!text.starts_with(declarationStart)) {
        return std::nullopt;
    }
    // Step 3.
    const std::size_t declarationEnd = text.find('>');
    if (declarationEnd == std::string_view::npos) {
        return std::nullopt;
    }
    // Steps 4 and 5: "encoding" before the end, then past it.
    const std::size_t found = text.substr(0, declarationEnd).find(encodingWord);
    if (found == std::string_view::npos) {
        return std::nullopt;
    }
    // Steps 6 to 9: spaces and controls, '=', spaces and controls. Running off the end is failure too.
    std::size_t position = skipSpaceAndControls(text, found + encodingWord.size());
    if (position >= text.size() || text[position] != '=') {
        return std::nullopt;
    }
    position = skipSpaceAndControls(text, position + 1);
    // Steps 10 to 12: a quote mark.
    if (position >= text.size() || (text[position] != '"' && text[position] != '\'')) {
        return std::nullopt;
    }
    const char quoteMark = text[position];
    ++position;
    // Steps 13 and 14: up to the same quote mark, wherever it is.
    const std::size_t endPosition = text.find(quoteMark, position);
    if (endPosition == std::string_view::npos) {
        return std::nullopt;
    }
    const std::string_view potentialEncoding = text.substr(position, endPosition - position);
    // Step 15.
    if (std::ranges::any_of(potentialEncoding, [](char byte) { return static_cast<std::uint8_t>(byte) <= 0x20; })) {
        return std::nullopt;
    }
    // Steps 16 to 18.
    const std::optional<Encoding> encoding = encoding::getEncoding(potentialEncoding);
    if (encoding == Encoding::utf16be || encoding == Encoding::utf16le) {
        return Encoding::utf8;
    }
    return encoding;
}

} // namespace html
