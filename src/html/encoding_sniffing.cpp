#include "html/encoding_sniffing.h"

#include "encoding/bom_sniff.h"
#include "encoding/utf8_decoder.h"
#include "html/head_scan.h"
#include "html/prescan.h"

#include <algorithm>

namespace html {

SniffedEncoding sniffEncoding(std::span<const std::uint8_t> bytes, const SniffOptions& options) {
    // Step 1: a byte order mark.
    if (const std::optional<encoding::Encoding> bom = encoding::bomSniff(bytes).encoding) {
        return {.encoding = *bom, .confidence = Confidence::certain};
    }
    // Step 2, a user's override: not yet, it needs a menu. Step 3, waiting for bytes: the caller's.
    // Step 4: the transport layer.
    if (options.transportEncoding) {
        return {.encoding = *options.transportEncoding, .confidence = Confidence::certain};
    }
    // Step 5, the prescan, which we replace with the head scan (head_scan.h, whatwg/html#6962), keeping the prescan's
    // XML declaration checks around it as Ladybird does: UTF-16 at the start, then plain XML in the first 1024 bytes.
    std::optional<encoding::Encoding> declared = getUtf16XmlDeclarationEncoding(bytes);
    if (!declared) {
        declared = scanHeadForEncoding(bytes, options.scripting);
    }
    if (!declared) {
        declared = getXmlEncoding(bytes.first(std::min(bytes.size(), prescanLength)));
    }
    if (declared) {
        return {.encoding = *declared, .confidence = Confidence::tentative};
    }
    // Steps 6 and 7 not yet: a parent document's encoding needs frames, an earlier visit's needs history.
    // Step 8, autodetection, for a whole local file only: valid UTF-8 is UTF-8, as the spec's note says such files
    // "are very likely to be", and Firefox (66 on), Chrome and Ladybird read them (docs/research/HEADLESS_DOM.md).
    // A page still arriving can't be checked whole; no frequency detector is planned (ENCODING.md, "Detection").
    if (options.wholeLocalFile && encoding::isUtf8(bytes)) {
        return {.encoding = encoding::Encoding::utf8, .confidence = Confidence::tentative};
    }
    // Step 9: the default.
    return {.encoding = options.fallback, .confidence = Confidence::tentative};
}

} // namespace html
