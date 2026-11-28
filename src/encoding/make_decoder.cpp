#include "encoding/make_decoder.h"

#include "encoding/bom_sniff.h"
#include "encoding/replacement_decoder.h"
#include "encoding/single_byte_decoder.h"
#include "encoding/utf16_decoder.h"
#include "encoding/utf8_decoder.h"
#include "encoding/x_user_defined_decoder.h"

namespace encoding {

namespace {

// Differs from the spec until phase 4 builds the CJK decoders (GBK, gb18030, Big5, EUC-JP, ISO-2022-JP, Shift_JIS,
// EUC-KR; ROADMAP.md): ASCII as itself, every other byte U+FFFD, so a page in one still shows its ASCII text.
class NotYetBuiltDecoder final : public Decoder {
public:
    void decode(std::span<const std::uint8_t> bytes, std::u16string& out) override {
        for (const std::uint8_t byte : bytes) {
            out.push_back(byte <= 0x7F ? char16_t{byte} : char16_t{0xFFFD});
        }
    }

    void finish(std::u16string&) override {}
};

} // namespace

std::unique_ptr<Decoder> makeDecoder(Encoding encoding) {
    if (const SingleByteIndex* index = singleByteIndex(encoding)) {
        return std::make_unique<SingleByteDecoder>(*index);
    }
    switch (encoding) {
    case Encoding::utf8:
        return std::make_unique<Utf8Decoder>();
    case Encoding::utf16be:
        return std::make_unique<Utf16Decoder>(true);
    case Encoding::utf16le:
        return std::make_unique<Utf16Decoder>(false);
    case Encoding::xUserDefined:
        return std::make_unique<XUserDefinedDecoder>();
    case Encoding::replacement:
        return std::make_unique<ReplacementDecoder>();
    default:
        return std::make_unique<NotYetBuiltDecoder>();
    }
}

std::u16string decode(std::span<const std::uint8_t> bytes, Encoding fallback) {
    // Steps 1 to 3: a byte order mark names the encoding and is read past, three bytes for UTF-8, two for UTF-16.
    Encoding encoding = fallback;
    const BomSniffResult bom = bomSniff(bytes);
    if (bom.encoding) {
        encoding = *bom.encoding;
        bytes = bytes.subspan(bom.length);
    }
    // Steps 4 and 5.
    std::unique_ptr<Decoder> decoder = makeDecoder(encoding);
    std::u16string out;
    decoder->decode(bytes, out);
    decoder->finish(out);
    return out;
}

} // namespace encoding
