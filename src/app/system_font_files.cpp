#include "app/system_font_files.h"

#include "platform/mapped_file.h"
#include "platform/system_fonts.h"

#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace app {

namespace {

class MappedFontFile final : public text::FontFile {
public:
    explicit MappedFontFile(platform::MappedFile mapped) : file(std::move(mapped)) {}

    std::span<const std::uint8_t> bytes() const override {
        return file.bytes();
    }

private:
    platform::MappedFile file;
};

platform::DefaultFamily defaultFamilyOf(css::GenericFamily family) {
    switch (family) {
    case css::GenericFamily::sansSerif:
        return platform::DefaultFamily::sansSerif;
    case css::GenericFamily::monospace:
        return platform::DefaultFamily::monospace;
    default:
        return platform::DefaultFamily::serif;
    }
}

} // namespace

std::unique_ptr<text::FontFile> mapFontFile(const platform::SystemFontFace& face) {
    auto mapped = platform::MappedFile::open(face.path);
    if (!mapped) {
        return nullptr;
    }
    return std::make_unique<MappedFontFile>(std::move(*mapped));
}

// Each default face is a .ttf of one face, so face 0, which the font cache opens.
std::unique_ptr<text::FontFile> SystemFontFiles::open(const layout::FaceKey& key) {
    const std::optional<platform::SystemFontFace> face =
        platform::findDefaultFont(defaultFamilyOf(key.family), key.bold, key.italic);
    return face ? mapFontFile(*face) : nullptr;
}

} // namespace app
