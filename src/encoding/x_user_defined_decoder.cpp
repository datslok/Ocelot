#include "encoding/x_user_defined_decoder.h"

namespace encoding {

void XUserDefinedDecoder::decode(std::span<const std::uint8_t> bytes, std::u16string& out) {
    for (const std::uint8_t byte : bytes) {
        // Steps 2 and 3.
        out.push_back(byte <= 0x7F ? char16_t{byte} : static_cast<char16_t>(0xF780 + byte - 0x80));
    }
}

// Step 1: end-of-queue finishes; no byte is ever left open.
void XUserDefinedDecoder::finish(std::u16string&) {}

} // namespace encoding
