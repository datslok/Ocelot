#include "encoding/single_byte_decoder.h"

namespace encoding {

void SingleByteDecoder::decode(std::span<const std::uint8_t> bytes, std::u16string& out) {
    for (const std::uint8_t byte : bytes) {
        // Step 2: an ASCII byte is its own code point.
        if (byte <= 0x7F) {
            out.push_back(byte);
            continue;
        }
        // Steps 3 to 5: the index's code point for pointer byte - 0x80, an error where it has none (0 in our table).
        const char16_t codePoint = index[byte - 0x80];
        out.push_back(codePoint == 0 ? char16_t{0xFFFD} : codePoint);
    }
}

// Step 1: end-of-queue finishes; no byte is ever left open.
void SingleByteDecoder::finish(std::u16string&) {}

} // namespace encoding
