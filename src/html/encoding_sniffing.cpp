#include "html/encoding_sniffing.h"

#include "encoding/bom_sniff.h"
#include "html/prescan.h"

namespace html {

SniffedEncoding sniffEncoding(std::span<const std::uint8_t> start, std::optional<encoding::Encoding> transportEncoding,
                              encoding::Encoding fallback) {
    // Step 1: a byte order mark.
    if (const std::optional<encoding::Encoding> bom = encoding::bomSniff(start).encoding) {
        return {.encoding = *bom, .confidence = Confidence::certain};
    }
    // Step 2, a user's override: not yet, it needs a menu. Step 3, waiting for bytes: the caller's.
    // Step 4: the transport layer.
    if (transportEncoding) {
        return {.encoding = *transportEncoding, .confidence = Confidence::certain};
    }
    // Step 5: the prescan, over the first prescanLength bytes only.
    if (const std::optional<encoding::Encoding> declared =
            prescan(start.first(std::min(start.size(), prescanLength)))) {
        return {.encoding = *declared, .confidence = Confidence::tentative};
    }
    // Steps 6 to 8 not yet: a parent document's encoding needs frames, an earlier visit's needs history, and no
    // detector is planned (docs/research/ENCODING.md, "Detection"). Step 9: the default.
    return {.encoding = fallback, .confidence = Confidence::tentative};
}

} // namespace html
