#pragma once

#include "base/pixel_buffer.h"

#include <filesystem>
#include <string_view>

namespace test {

// tests.exe --save-references (ninja reftest-save) sets this: reference checks then save the pictures instead.
// Gives the value before.
bool setSavingReferences(bool saving);

// A picture saved as a PNG, its folder made first. Throws when it cannot be written.
void writePng(const std::filesystem::path& path, const base::PixelBuffer& picture);

// Where references are kept, and where pictures that fail are saved to look at.
struct ReferenceFolders {
    std::filesystem::path references;
    std::filesystem::path failures;
};

// tests/references in the repo; reftest/ in the build folder.
ReferenceFolders repoReferenceFolders();

/*
 * The picture against <references>/<name>.png, by compareImages' default tolerance. A missing or different reference
 * fails, with the picture and, when sizes match, a heatmap saved in the failures folder to look at.
 * While saving references, the picture becomes the reference instead.
 */
void checkReferencePicture(const base::PixelBuffer& picture, std::string_view name, const ReferenceFolders& folders,
                           std::string_view file, int line);

} // namespace test

#define CHECK_REFERENCE(picture, name)                                                                                 \
    ::test::checkReferencePicture((picture), (name), ::test::repoReferenceFolders(), __FILE__, __LINE__)
