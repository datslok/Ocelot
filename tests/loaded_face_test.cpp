#include "test.h"

#include "text/line_metrics.h"
#include "text/loaded_face.h"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

// A font file's face opened once for shaping and drawing (docs/research/FIRST_LAYOUT.md), from bytes held by whoever
// gives them.

namespace {

class BytesFontFile final : public text::FontFile {
public:
    explicit BytesFontFile(std::string bytes) : data(bytes.begin(), bytes.end()) {}

    std::span<const std::uint8_t> bytes() const override {
        return data;
    }

private:
    std::vector<std::uint8_t> data;
};

std::unique_ptr<text::FontFile> ahemFile() {
    return std::make_unique<BytesFontFile>(test::readSourceFile("build/third_party/fonts/Ahem/Ahem.ttf"));
}

} // namespace

// Ahem: 1000 units an em, every glyph a square, ascent 800 and descent 200 (its OS/2 win values).
TEST(loadedFaceOpensAFontsFace) {
    const std::unique_ptr<text::LoadedFace> face = text::LoadedFace::open(ahemFile(), 0, 7);
    REQUIRE(face != nullptr);
    CHECK_EQUAL(face->unitsPerEm(), 1000);
    CHECK(face->lineMetrics() == text::fontLineMetrics(face->font()));
    CHECK_EQUAL(face->lineMetrics().ascent, 800);
    const text::DrawnFace drawn = face->drawn();
    CHECK_EQUAL(drawn.id, 7u);
    CHECK_EQUAL(drawn.unitsPerEm, 1000);
    std::vector<text::ShapedGlyph> glyphs;
    const std::u16string text = u"ab";
    face->shaper().shape(text, glyphs);
    CHECK_EQUAL(glyphs.size(), std::size_t{2});
}

// Bytes that are not a font, or no file, open nothing.
TEST(loadedFaceRefusesWhatIsNotAFont) {
    CHECK(text::LoadedFace::open(std::make_unique<BytesFontFile>("not a font"), 0, 1) == nullptr);
    CHECK(text::LoadedFace::open(nullptr, 0, 1) == nullptr);
    CHECK(text::LoadedFace::open(ahemFile(), 5, 1) == nullptr);
}
