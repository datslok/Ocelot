#include "encoding/utf8_decoder.h"

#include "base/utf16.h"
#include "encoding/bom_sniff.h"

namespace encoding {

namespace {

constexpr char16_t replacementCharacter = 0xFFFD;

} // namespace

// https://encoding.spec.whatwg.org/#utf-8-decoder, the handler run once per byte. "Restore byte to ioQueue" is done
// by not moving past it, so the loop reads it again.
template <typename OnCodePoint, typename OnError>
void Utf8Decoder::handle(std::span<const std::uint8_t> bytes, OnCodePoint onCodePoint, OnError onError) {
    std::size_t index = 0;
    while (index < bytes.size()) {
        const std::uint8_t byte = bytes[index];

        // Step 3: no sequence open, so this byte starts one.
        if (bytesNeeded == 0) {
            ++index;
            if (byte <= 0x7F) {
                onCodePoint(byte);
            } else if (byte >= 0xC2 && byte <= 0xDF) {
                bytesNeeded = 1;
                codePoint = byte & 0x1F;
            } else if (byte >= 0xE0 && byte <= 0xEF) {
                if (byte == 0xE0) {
                    lowerBoundary = 0xA0;
                }
                if (byte == 0xED) {
                    upperBoundary = 0x9F;
                }
                bytesNeeded = 2;
                codePoint = byte & 0xF;
            } else if (byte >= 0xF0 && byte <= 0xF4) {
                if (byte == 0xF0) {
                    lowerBoundary = 0x90;
                }
                if (byte == 0xF4) {
                    upperBoundary = 0x8F;
                }
                bytesNeeded = 3;
                codePoint = byte & 0x7;
            } else {
                onError();
            }
            continue;
        }

        // Step 4: not a continuation byte allowed here. Drop the open sequence and read this byte again.
        if (byte < lowerBoundary || byte > upperBoundary) {
            codePoint = 0;
            bytesNeeded = 0;
            bytesSeen = 0;
            lowerBoundary = 0x80;
            upperBoundary = 0xBF;
            onError();
            continue;
        }

        // Steps 5 to 8: take the byte's six bits; wait for more if the sequence is not complete.
        ++index;
        lowerBoundary = 0x80;
        upperBoundary = 0xBF;
        codePoint = (codePoint << 6) | (byte & 0x3F);
        ++bytesSeen;
        if (bytesSeen != bytesNeeded) {
            continue;
        }

        // Steps 9 to 11. The boundaries keep surrogates and values past U+10FFFF out, so this is a scalar value.
        onCodePoint(codePoint);
        codePoint = 0;
        bytesNeeded = 0;
        bytesSeen = 0;
    }
}

// An error is written as U+FFFD (the "replacement" error mode).
void Utf8Decoder::decode(std::span<const std::uint8_t> bytes, std::u16string& out) {
    handle(
        bytes, [&out](char32_t codePoint) { base::appendUtf16(codePoint, out); },
        [&out] { out.push_back(replacementCharacter); });
}

// Step 1, for end-of-queue. The spec only clears bytes needed, as a decoder there lives for one stream; we clear
// everything so the same decoder can start a new stream cleanly.
void Utf8Decoder::finish(std::u16string& out) {
    if (bytesNeeded != 0) {
        out.push_back(replacementCharacter);
    }
    *this = Utf8Decoder{};
}

std::u16string utf8Decode(std::span<const std::uint8_t> bytes) {
    // Steps 1 and 2: peek three bytes and drop them if they are UTF-8's byte order mark.
    const BomSniffResult bom = bomSniff(bytes);
    if (bom.encoding == Encoding::utf8) {
        bytes = bytes.subspan(bom.length);
    }
    // Step 3.
    return utf8DecodeWithoutBom(bytes);
}

std::u16string utf8DecodeWithoutBom(std::span<const std::uint8_t> bytes) {
    Utf8Decoder decoder;
    std::u16string out;
    decoder.decode(bytes, out);
    decoder.finish(out);
    return out;
}

bool isUtf8(std::span<const std::uint8_t> bytes) {
    Utf8Decoder decoder;
    bool valid = true;
    decoder.handle(bytes, [](char32_t) {}, [&valid] { valid = false; });
    // End-of-queue with a sequence open is an error too (step 1).
    return valid && decoder.bytesNeeded == 0;
}

} // namespace encoding
