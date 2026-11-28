#include "encoding/bom_sniff.h"

namespace encoding {

BomSniffResult bomSniff(std::span<const std::uint8_t> start) {
    // Step 1: peek three bytes; steps 2 to 4 test them in the spec's order.
    if (start.size() >= 3 && start[0] == 0xEF && start[1] == 0xBB && start[2] == 0xBF) {
        return {.encoding = Encoding::utf8, .length = 3};
    }
    if (start.size() >= 2 && start[0] == 0xFE && start[1] == 0xFF) {
        return {.encoding = Encoding::utf16be, .length = 2};
    }
    if (start.size() >= 2 && start[0] == 0xFF && start[1] == 0xFE) {
        return {.encoding = Encoding::utf16le, .length = 2};
    }
    // Step 5.
    return {};
}

} // namespace encoding
