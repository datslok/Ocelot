#include "file_names.h"
#include "test.h"

#include "base/byte_view.h"
#include "platform/mapped_file.h"
#include "platform/system_fonts.h"
#include "text/character_map.h"
#include "text/font.h"
#include "text/glyph_data.h"
#include "text/kerning.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
#include <vector>

// Windows' own fonts: DirectWrite's list sorted and each face once, and every face on this machine mapped, opened and
// read by our parser. Microsoft's fonts cannot be shipped, so these read whatever the machine has.

namespace {

bool lists(const std::vector<platform::SystemFontFace>& faces, const std::string& fileName, std::uint32_t faceIndex) {
    return std::ranges::any_of(faces, [&](const platform::SystemFontFace& face) {
        return test::lowercaseFileName(face.path) == fileName && face.faceIndex == faceIndex;
    });
}

// Why our parser refuses the face, or nothing: the file maps, the font opens, its cmap, glyph data and kerning read,
// and the glyph of each printable ASCII character it maps has an outline.
std::string refusalOf(const platform::SystemFontFace& face) {
    const auto file = platform::MappedFile::open(face.path);
    if (!file) {
        return std::format("not mapped: {}", platform::nameOf(file.error()));
    }
    const auto font = text::openFont(base::ByteView(file->bytes()), face.faceIndex);
    if (!font) {
        return std::format("not opened: {}", text::nameOf(font.error()));
    }
    const auto characters = text::readCharacterMap(*font);
    if (!characters) {
        return std::format("no cmap: {}", text::nameOf(characters.error()));
    }
    const auto glyphs = text::GlyphData::read(*font);
    if (!glyphs) {
        return std::format("no glyphs: {}", text::nameOf(glyphs.error()));
    }
    text::GlyphOutline outline;
    for (char32_t character = U'!'; character <= U'~'; ++character) {
        const std::uint16_t glyph = characters->glyphFor(character);
        if (const auto drawn = glyphs->outline(glyph, outline); !drawn) {
            return std::format("glyph {} refused: {}", glyph, text::nameOf(drawn.error()));
        }
    }
    static_cast<void>(text::Kerning::read(*font, text::tagOf("latn"), 0));
    return "";
}

} // namespace

// Sorted by path then face index, no face twice; Arial and Segoe UI, on every Windows since Vista, among them, and
// both faces of Cambria's collection: Cambria and Cambria Math.
TEST(systemFontsListed) {
    const auto faces = platform::listSystemFonts();
    REQUIRE(!faces.empty());
    CHECK(std::ranges::is_sorted(faces));
    CHECK(std::ranges::adjacent_find(faces) == faces.end());
    CHECK(lists(faces, "arial.ttf", 0));
    CHECK(lists(faces, "segoeui.ttf", 0));
    CHECK(lists(faces, "cambria.ttc", 0));
    CHECK(lists(faces, "cambria.ttc", 1));
}

// Found by file name whatever its case, as Windows spells some upper case; a name not installed is nothing.
TEST(systemFontFoundByFileName) {
    const auto segoeUi = platform::findSystemFont("SegoeUI.TTF");
    REQUIRE(segoeUi.has_value());
    CHECK_EQUAL(test::lowercaseFileName(segoeUi->path), "segoeui.ttf");
    CHECK_EQUAL(segoeUi->faceIndex, 0u);
    CHECK(!platform::findSystemFont("no-such-font.ttf").has_value());
    CHECK(!platform::findSystemFont("segoeui.tt").has_value());
}

// Every face installed is read by our parser: none refused.
TEST(systemFontsEveryFaceReads) {
    const auto faces = platform::listSystemFonts();
    std::size_t refused = 0;
    std::string firstRefusal;
    for (const platform::SystemFontFace& face : faces) {
        const std::string refusal = refusalOf(face);
        if (!refusal.empty() && refused++ == 0) {
            firstRefusal = std::format("{} #{}: {}", test::utf8Of(face.path), face.faceIndex, refusal);
        }
    }
    CHECK_EQUAL(firstRefusal, std::string());
    CHECK_EQUAL(refused, 0u);
}

// Each generic family's four faces, by Windows' file names: on every Windows since XP.
TEST(systemFontsHaveTheDefaultFamilies) {
    using platform::DefaultFamily;
    const auto nameOf = [](DefaultFamily family, bool bold, bool italic) {
        const auto face = platform::findDefaultFont(family, bold, italic);
        return face ? test::lowercaseFileName(face->path) : std::string("none");
    };
    CHECK_EQUAL(nameOf(DefaultFamily::serif, false, false), "times.ttf");
    CHECK_EQUAL(nameOf(DefaultFamily::serif, true, true), "timesbi.ttf");
    CHECK_EQUAL(nameOf(DefaultFamily::sansSerif, false, true), "ariali.ttf");
    CHECK_EQUAL(nameOf(DefaultFamily::monospace, true, false), "consolab.ttf");
    CHECK_EQUAL(nameOf(DefaultFamily::monospace, true, true), "consolaz.ttf");
}
