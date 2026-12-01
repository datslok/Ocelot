#include "test.h"

#include "css/computed_style.h"
#include "layout/font_cache.h"
#include "text/loaded_face.h"

#include <cstdint>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <tuple>
#include <vector>

// Faces for styles (docs/research/FIRST_LAYOUT.md): a style's family, weight and style to a face, each face opened
// once, a missing one falling back.

namespace {

using css::GenericFamily;
using layout::FaceKey;

class BytesFontFile final : public text::FontFile {
public:
    explicit BytesFontFile(const std::string& bytes) : data(bytes.begin(), bytes.end()) {}

    std::span<const std::uint8_t> bytes() const override {
        return data;
    }

private:
    std::vector<std::uint8_t> data;
};

// Ahem for the faces it has, counting what is asked of it.
class FakeSource final : public layout::FontFileSource {
public:
    explicit FakeSource(std::set<std::tuple<GenericFamily, bool, bool>> faces) : available(std::move(faces)) {}

    std::unique_ptr<text::FontFile> open(const FaceKey& key) override {
        opened.push_back(key);
        if (!available.contains({key.family, key.bold, key.italic})) {
            return nullptr;
        }
        return std::make_unique<BytesFontFile>(test::readSourceFile("build/third_party/fonts/Ahem/Ahem.ttf"));
    }

    std::set<std::tuple<GenericFamily, bool, bool>> available;
    std::vector<FaceKey> opened;
};

css::InheritedStyle styleOf(GenericFamily family, std::uint16_t weight, css::FontStyle style) {
    css::InheritedStyle inherited;
    inherited.fontFamily = family;
    inherited.fontWeight = weight;
    inherited.fontStyle = style;
    return inherited;
}

} // namespace

// https://drafts.csswg.org/css-fonts-4/#font-style-matching, step 4's weights with a family's 400 and 700 faces: over
// 500 the bold one, else the regular.
TEST(fontCacheMatchesWeightsToRegularOrBold) {
    for (const std::uint16_t weight : {100, 400, 500}) {
        CHECK(!layout::faceKeyFor(styleOf(GenericFamily::serif, weight, css::FontStyle::normal)).bold);
    }
    for (const std::uint16_t weight : {501, 600, 700, 900}) {
        CHECK(layout::faceKeyFor(styleOf(GenericFamily::serif, weight, css::FontStyle::normal)).bold);
    }
    const FaceKey key = layout::faceKeyFor(styleOf(GenericFamily::monospace, 400, css::FontStyle::italic));
    CHECK(key == (FaceKey{.family = GenericFamily::monospace, .bold = false, .italic = true}));
}

// A face is opened once and shared; each face its own id for the glyph cache.
TEST(fontCacheOpensEachFaceOnce) {
    FakeSource source({{GenericFamily::serif, false, false}, {GenericFamily::serif, true, false}});
    layout::FontCache cache(source);
    const FaceKey regular{.family = GenericFamily::serif, .bold = false, .italic = false};
    const FaceKey bold{.family = GenericFamily::serif, .bold = true, .italic = false};
    const text::LoadedFace* first = cache.face(regular);
    REQUIRE(first != nullptr);
    CHECK(cache.face(regular) == first);
    const text::LoadedFace* boldFace = cache.face(bold);
    REQUIRE(boldFace != nullptr);
    CHECK(boldFace != first);
    CHECK(boldFace->drawn().id != first->drawn().id);
    CHECK_EQUAL(source.opened.size(), std::size_t{2});
    // Every one of the 12 faces has its own: none mistaken for another of another family, weight or style.
    std::set<std::tuple<GenericFamily, bool, bool>> all;
    for (const GenericFamily family : {GenericFamily::serif, GenericFamily::sansSerif, GenericFamily::monospace}) {
        for (const bool isBold : {false, true}) {
            for (const bool isItalic : {false, true}) {
                all.insert({family, isBold, isItalic});
            }
        }
    }
    FakeSource everything(all);
    layout::FontCache full(everything);
    std::set<text::FaceId> ids;
    for (const auto& [family, isBold, isItalic] : all) {
        ids.insert(full.face({.family = family, .bold = isBold, .italic = isItalic})->drawn().id);
    }
    CHECK_EQUAL(ids.size(), std::size_t{12});
}

// A missing face falls back as CSS Fonts' matching would to the faces there are (bold and italic synthesis come
// later): the regular weight, then the upright style, then the serif family; nothing at all gives none.
TEST(fontCacheFallsBackToFacesThereAre) {
    FakeSource source({{GenericFamily::monospace, false, true}, {GenericFamily::serif, false, false}});
    layout::FontCache cache(source);
    const text::LoadedFace* italic = cache.face({.family = GenericFamily::monospace, .bold = false, .italic = true});
    CHECK(cache.face({.family = GenericFamily::monospace, .bold = true, .italic = true}) == italic);
    const text::LoadedFace* serif = cache.face({.family = GenericFamily::serif, .bold = false, .italic = false});
    REQUIRE(serif != nullptr);
    CHECK(serif != italic);
    CHECK(cache.face({.family = GenericFamily::monospace, .bold = true, .italic = false}) == serif);
    CHECK(cache.face({.family = GenericFamily::sansSerif, .bold = false, .italic = true}) == serif);
    // Each face asked of the source once, found or not.
    const std::size_t asked = source.opened.size();
    cache.face({.family = GenericFamily::sansSerif, .bold = false, .italic = true});
    CHECK_EQUAL(source.opened.size(), asked);
    // A bold face with no bold italic: bold before italic, the weight matched before the style is given up.
    FakeSource boldOnly({{GenericFamily::serif, true, false}, {GenericFamily::serif, false, true}});
    layout::FontCache boldCache(boldOnly);
    CHECK(boldCache.face({.family = GenericFamily::serif, .bold = true, .italic = true}) ==
          boldCache.face({.family = GenericFamily::serif, .bold = false, .italic = true}));
    FakeSource uprightOnly({{GenericFamily::serif, true, false}, {GenericFamily::serif, false, false}});
    layout::FontCache uprightCache(uprightOnly);
    CHECK(uprightCache.face({.family = GenericFamily::serif, .bold = true, .italic = true}) ==
          uprightCache.face({.family = GenericFamily::serif, .bold = true, .italic = false}));
    FakeSource empty({});
    layout::FontCache none(empty);
    CHECK(none.face({.family = GenericFamily::serif, .bold = false, .italic = false}) == nullptr);
}

// A display list names faces by id, no pointers (CLAUDE.md rule 9): each opened face found again by its id; an id no
// face has, or one of a face not opened yet, finds none.
TEST(fontCacheFindsAFaceByItsId) {
    FakeSource source({{GenericFamily::serif, false, false}, {GenericFamily::monospace, true, true}});
    layout::FontCache cache(source);
    const text::LoadedFace* serif = cache.face({.family = GenericFamily::serif, .bold = false, .italic = false});
    const text::LoadedFace* monospace = cache.face({.family = GenericFamily::monospace, .bold = true, .italic = true});
    REQUIRE(serif != nullptr);
    REQUIRE(monospace != nullptr);
    CHECK(cache.faceWithId(serif->drawn().id) == serif);
    CHECK(cache.faceWithId(monospace->drawn().id) == monospace);
    CHECK(cache.faceWithId(0) == nullptr);
    CHECK(cache.faceWithId(13) == nullptr);
    CHECK(cache.faceWithId(1000000) == nullptr);
    const layout::FontCache unopened(source);
    CHECK(unopened.faceWithId(serif->drawn().id) == nullptr);
}
