#include "layout/font_cache.h"

#include <utility>

namespace layout {

namespace {

std::size_t indexOf(const FaceKey& key) {
    return static_cast<std::size_t>(key.family) * 4 + (key.bold ? 2 : 0) + (key.italic ? 1 : 0);
}

// Ids from 1: the glyph cache's 0 is the paragraph view's until it goes.
text::FaceId idOf(std::size_t index) {
    return static_cast<text::FaceId>(index + 1);
}

} // namespace

FaceKey faceKeyFor(const css::InheritedStyle& style) {
    return {.family = style.fontFamily,
            .bold = style.fontWeight > 500,
            .italic = style.fontStyle == css::FontStyle::italic};
}

FontCache::FontCache(FontFileSource& fileSource) : source(fileSource) {}

text::LoadedFace* FontCache::exactFace(const FaceKey& key) {
    const std::size_t index = indexOf(key);
    if (!asked[index]) {
        asked[index] = true;
        faces[index] = text::LoadedFace::open(source.open(key), 0, idOf(index));
    }
    return faces[index].get();
}

text::LoadedFace* FontCache::face(const FaceKey& key) {
    const FaceKey regular{.family = key.family, .bold = false, .italic = key.italic};
    const FaceKey upright{.family = key.family, .bold = key.bold, .italic = false};
    const FaceKey plain{.family = key.family, .bold = false, .italic = false};
    const FaceKey serif{.family = css::GenericFamily::serif, .bold = false, .italic = false};
    for (const FaceKey& candidate : {key, regular, upright, plain, serif}) {
        if (text::LoadedFace* found = exactFace(candidate)) {
            return found;
        }
    }
    return nullptr;
}

text::LoadedFace* FontCache::faceWithId(text::FaceId id) const {
    if (id == 0 || id > faceCount) {
        return nullptr;
    }
    return faces[id - 1].get();
}

} // namespace layout
