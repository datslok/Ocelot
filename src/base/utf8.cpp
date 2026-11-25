#include "base/utf8.h"

#include <stdexcept>

namespace base {

namespace {

constexpr char32_t replacementCharacter = 0xFFFD;

bool isSurrogate(char32_t codePoint) {
    return codePoint >= 0xD800 && codePoint <= 0xDFFF;
}

} // namespace

// https://encoding.spec.whatwg.org/#utf-8-decoder, the handler run once per byte. "Restore byte to ioQueue" is done
// by not moving past it, so the loop reads it again. An error is written as U+FFFD (the "replacement" error mode).
void Utf8Decoder::decode(std::span<const std::uint8_t> bytes, std::u32string& out) {
    std::size_t index = 0;
    while (index < bytes.size()) {
        std::uint8_t byte = bytes[index];

        // Step 3: no sequence open, so this byte starts one.
        if (bytesNeeded == 0) {
            ++index;
            if (byte <= 0x7F) {
                out.push_back(byte);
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
                out.push_back(replacementCharacter);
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
            out.push_back(replacementCharacter);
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

        // Steps 9 to 11.
        out.push_back(codePoint);
        codePoint = 0;
        bytesNeeded = 0;
        bytesSeen = 0;
    }
}

// Step 1, for end-of-queue. The spec only clears bytes needed, as a decoder there lives for one stream; we clear
// everything so the same decoder can start a new stream cleanly.
void Utf8Decoder::finish(std::u32string& out) {
    if (bytesNeeded != 0) {
        out.push_back(replacementCharacter);
    }
    *this = Utf8Decoder{};
}

std::u32string decodeUtf8(std::span<const std::uint8_t> bytes) {
    Utf8Decoder decoder;
    std::u32string out;
    decoder.decode(bytes, out);
    decoder.finish(out);
    return out;
}

// https://encoding.spec.whatwg.org/#utf-8-encoder, steps 3 to 6: the lead byte carries the length (its "offset"),
// then six bits per continuation byte, highest first.
void appendUtf8(char32_t codePoint, std::string& out) {
    if (isSurrogate(codePoint) || codePoint > 0x10FFFF) {
        throw std::invalid_argument("appendUtf8: not a Unicode scalar value");
    }
    if (codePoint <= 0x7F) {
        out.push_back(static_cast<char>(codePoint));
        return;
    }
    int count = 0;
    std::uint8_t offset = 0;
    if (codePoint <= 0x7FF) {
        count = 1;
        offset = 0xC0;
    } else if (codePoint <= 0xFFFF) {
        count = 2;
        offset = 0xE0;
    } else {
        count = 3;
        offset = 0xF0;
    }
    out.push_back(static_cast<char>((codePoint >> (6 * count)) + offset));
    for (int shift = 6 * (count - 1); shift >= 0; shift -= 6) {
        out.push_back(static_cast<char>(0x80 | ((codePoint >> shift) & 0x3F)));
    }
}

std::string encodeUtf8(std::u32string_view codePoints) {
    std::string out;
    for (char32_t codePoint : codePoints) {
        appendUtf8(codePoint, out);
    }
    return out;
}

} // namespace base
