#pragma once

#include <compare>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>

namespace platform {

// One face of an installed font: its file and its index there, 0 unless the file is a collection. Plain data, so the
// list can later cross to a sandboxed page process as a message (rule 9); names, weights and styles are the font's
// own, read by our parser.
struct SystemFontFace {
    std::filesystem::path path;
    std::uint32_t faceIndex = 0;

    auto operator<=>(const SystemFontFace&) const = default;
};

// Every face of the fonts installed on this machine, for all users and for this one, from DirectWrite's system font
// set (docs/research/FONTS.md): sorted by path then face index, each once, so the list is the same each run
// (rule 10). Only fonts on this machine's disks, never ones Windows would download first. Empty when DirectWrite
// cannot be reached. Made when called, nothing kept after: the caller keeps the list if it wants it.
std::vector<SystemFontFace> listSystemFonts();

// The first face, by listSystemFonts' order, of the file of this name, matched without regard to ASCII case
// ("segoeui.ttf"): Windows' own fonts have the same file names on every version, where family names are localised.
std::optional<SystemFontFace> findSystemFont(std::string_view fileName);

// CSS's generic families, as the platform's default fonts serve them.
enum class DefaultFamily : std::uint8_t { serif, sansSerif, monospace };

// The installed face for a generic family's weight and style, as Chrome's and Firefox's defaults on Windows
// (docs/research/FIRST_LAYOUT.md): Times New Roman, Arial and Consolas (Firefox's; Chrome's with ClearType on), one
// file a weight and style. Nothing when that file is not installed. Each call lists the system's fonts.
std::optional<SystemFontFace> findDefaultFont(DefaultFamily family, bool bold, bool italic);

// DWRITE_FONT_METRICS' line spacing fields, in font units, as DirectWrite types them.
struct DirectWriteLineMetrics {
    std::uint16_t designUnitsPerEm = 0;
    std::uint16_t ascent = 0;
    std::uint16_t descent = 0;
    std::int16_t lineGap = 0;
};

// What DirectWrite itself reads as the face's line spacing: the oracle the line metrics tests check ours against.
// Nothing when DirectWrite cannot open the face.
std::optional<DirectWriteLineMetrics> directWriteLineMetrics(const SystemFontFace& face);

} // namespace platform
