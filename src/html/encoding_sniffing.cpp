#include "html/encoding_sniffing.h"

#include "encoding/bom_sniff.h"
#include "html/head_scan.h"
#include "html/prescan.h"

#include <algorithm>

namespace html {

SniffedEncoding sniffEncoding(std::span<const std::uint8_t> bytes, std::optional<encoding::Encoding> transportEncoding,
                              encoding::Encoding fallback, bool scripting) {
    // Step 1: a byte order mark.
    if (const std::optional<encoding::Encoding> bom = encoding::bomSniff(bytes).encoding) {
        return {.encoding = *bom, .confidence = Confidence::certain};
    }
    // Step 2, a user's override: not yet, it needs a menu. Step 3, waiting for bytes: the caller's.
    // Step 4: the transport layer.
    if (transportEncoding) {
        return {.encoding = *transportEncoding, .confidence = Confidence::certain};
    }
    // Step 5, the prescan, which we replace with the head scan (head_scan.h, whatwg/html#6962), keeping the prescan's
    // XML declaration checks around it as Ladybird does: UTF-16 at the start, then plain XML in the first 1024 bytes.
    std::optional<encoding::Encoding> declared = getUtf16XmlDeclarationEncoding(bytes);
    if (!declared) {
        declared = scanHeadForEncoding(bytes, scripting);
    }
    if (!declared) {
        declared = getXmlEncoding(bytes.first(std::min(bytes.size(), prescanLength)));
    }
    if (declared) {
        return {.encoding = *declared, .confidence = Confidence::tentative};
    }
    // Steps 6 to 8 not yet: a parent document's encoding needs frames, an earlier visit's needs history, and no
    // detector is planned (docs/research/ENCODING.md, "Detection"). Step 9: the default.
    return {.encoding = fallback, .confidence = Confidence::tentative};
}

} // namespace html
