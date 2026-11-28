#include "encoding/replacement_decoder.h"

namespace encoding {

// Steps 2 and 3: the first byte is the one error; every byte after it finishes with nothing.
void ReplacementDecoder::decode(std::span<const std::uint8_t> bytes, std::u16string& out) {
    if (!bytes.empty() && !errorReturned) {
        errorReturned = true;
        out.push_back(0xFFFD);
    }
}

// Step 1. Cleared so the decoder can start a new stream.
void ReplacementDecoder::finish(std::u16string&) {
    errorReturned = false;
}

} // namespace encoding
