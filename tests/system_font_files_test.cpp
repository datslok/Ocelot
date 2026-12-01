#include "test.h"

#include "app/system_font_files.h"
#include "platform/system_fonts.h"

#include <filesystem>
#include <memory>

// The system's default fonts as the font cache's source: each family's face mapped from its file.
TEST(systemFontFilesMapEachFamilysFace) {
    app::SystemFontFiles files;
    const auto sizeOf = [&files](css::GenericFamily family, bool bold, bool italic) {
        const std::unique_ptr<text::FontFile> file = files.open({.family = family, .bold = bold, .italic = italic});
        return file ? file->bytes().size() : 0;
    };
    const auto fileSize = [](platform::DefaultFamily family, bool bold, bool italic) {
        return static_cast<std::size_t>(
            std::filesystem::file_size(platform::findDefaultFont(family, bold, italic).value().path));
    };
    CHECK_EQUAL(sizeOf(css::GenericFamily::serif, false, false),
                fileSize(platform::DefaultFamily::serif, false, false));
    CHECK_EQUAL(sizeOf(css::GenericFamily::sansSerif, true, false),
                fileSize(platform::DefaultFamily::sansSerif, true, false));
    CHECK_EQUAL(sizeOf(css::GenericFamily::monospace, false, true),
                fileSize(platform::DefaultFamily::monospace, false, true));
}
