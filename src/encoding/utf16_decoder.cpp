#include "encoding/utf16_decoder.h"

#include "base/utf16.h"

namespace encoding {

namespace {

constexpr char16_t replacementCharacter = 0xFFFD;

} // namespace

void Utf16Decoder::decode(std::span<const std::uint8_t> bytes, std::u16string& out) {
    for (const std::uint8_t byte : bytes) {
        // Step 3: the first byte of a code unit waits for the second.
        if (!leadingByte) {
            leadingByte = byte;
            continue;
        }
        // Step 4: the two bytes in the encoding's order.
        const char16_t codeUnit = isBigEndian ? static_cast<char16_t>((*leadingByte << 8) | byte)
                                              : static_cast<char16_t>((byte << 8) | *leadingByte);
        leadingByte.reset();
        takeCodeUnit(codeUnit, out);
    }
}

// Steps 5 to 8, once a code unit is whole.
void Utf16Decoder::takeCodeUnit(char16_t codeUnit, std::u16string& out) {
    // Step 5: a leading surrogate waits for a trailing one. Anything else is an error, and its two bytes go back to
    // be read again: they make the same code unit, so it is taken again here rather than re-read byte by byte.
    if (leadingSurrogate) {
        const char16_t leading = *leadingSurrogate;
        leadingSurrogate.reset();
        if (base::isLowSurrogate(codeUnit)) {
            out.push_back(leading);
            out.push_back(codeUnit);
            return;
        }
        out.push_back(replacementCharacter);
    }
    // Step 6.
    if (base::isHighSurrogate(codeUnit)) {
        leadingSurrogate = codeUnit;
        return;
    }
    // Steps 7 and 8: a trailing surrogate alone is an error; anything else is its own code point.
    out.push_back(base::isLowSurrogate(codeUnit) ? replacementCharacter : codeUnit);
}

// Steps 1 and 2: at end-of-queue, a byte or a leading surrogate still waiting is one error. Cleared so the decoder can
// start a new stream.
void Utf16Decoder::finish(std::u16string& out) {
    if (leadingByte || leadingSurrogate) {
        out.push_back(replacementCharacter);
    }
    leadingByte.reset();
    leadingSurrogate.reset();
}

} // namespace encoding
