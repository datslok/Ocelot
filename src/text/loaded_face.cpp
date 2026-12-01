#include "text/loaded_face.h"

#include "base/byte_view.h"
#include "text/lookup_plan.h"
#include "text/table_directory.h"

#include <utility>

namespace text {

std::unique_ptr<LoadedFace> LoadedFace::open(std::unique_ptr<FontFile> file, std::uint32_t faceIndex, FaceId id) {
    if (file == nullptr) {
        return nullptr;
    }
    const auto font = openFont(base::ByteView(file->bytes()), faceIndex);
    if (!font) {
        return nullptr;
    }
    auto glyphs = GlyphData::read(*font);
    auto shaper = Shaper::read(*font, tagOf("latn"), 0, latinSubstitutionFeatures);
    if (!glyphs || !shaper) {
        return nullptr;
    }
    // Not std::make_unique: the constructor is private. The bytes stay where they are when the file's owner moves, so
    // what views them stays valid.
    return std::unique_ptr<LoadedFace>(
        new LoadedFace(std::move(file), *font, std::move(*glyphs), std::move(*shaper), id));
}

LoadedFace::LoadedFace(std::unique_ptr<FontFile> file, const Font& font, GlyphData glyphData, Shaper shaper, FaceId id)
    : fontFile(std::move(file)), openedFont(font), glyphs(std::move(glyphData)), latinShaper(std::move(shaper)),
      metrics(fontLineMetrics(openedFont)), faceId(id) {}

} // namespace text
