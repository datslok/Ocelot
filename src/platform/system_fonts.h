#pragma once

#include <compare>
#include <cstdint>
#include <filesystem>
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

} // namespace platform
