#include "reference_picture.h"

#include "image_compare.h"
#include "png_reader.h"
#include "test.h"

#include "image/png_writer.h"

#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace test {

namespace {

bool savingReferences = false;

// A path as Windows writes it, with backslashes, for messages.
std::string shown(std::filesystem::path path) {
    return path.make_preferred().string();
}

void writePng(const std::filesystem::path& path, const base::PixelBuffer& picture) {
    std::filesystem::create_directories(path.parent_path());
    const std::vector<std::uint8_t> png = image::encodePng(picture);
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    if (!file) {
        throw std::runtime_error(std::format("cannot write {}", shown(path)));
    }
}

std::vector<std::uint8_t> readBytes(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

} // namespace

bool setSavingReferences(bool saving) {
    return std::exchange(savingReferences, saving);
}

ReferenceFolders repoReferenceFolders() {
    return {.references = std::filesystem::path(OCELOT_SOURCE_DIR) / "tests" / "references",
            .failures = std::filesystem::path(OCELOT_BINARY_DIR) / "reftest"};
}

void checkReferencePicture(const base::PixelBuffer& picture, std::string_view name, const ReferenceFolders& folders,
                           std::string_view file, int line) {
    const std::filesystem::path reference = folders.references / std::format("{}.png", name);
    const std::filesystem::path candidate = folders.failures / std::format("{}.png", name);
    if (savingReferences) {
        writePng(reference, picture);
        return;
    }
    if (!std::filesystem::exists(reference)) {
        writePng(candidate, picture);
        recordFailure(file, line,
                      std::format("no reference {}: look at {}, then save it with ninja -C build/release reftest-save",
                                  shown(reference), shown(candidate)));
        return;
    }
    const auto saved = readOurPng(readBytes(reference));
    if (!saved) {
        recordFailure(file, line, std::format("reference {} unreadable: {}", name, saved.error()));
        return;
    }
    const ImageComparison comparison = compareImages(*saved, picture);
    if (comparison.passes) {
        return;
    }
    writePng(candidate, picture);
    if (!comparison.sameSize) {
        recordFailure(file, line,
                      std::format("{} is {} by {}, its reference {} by {}; picture: {}", name, picture.width(),
                                  picture.height(), saved->width(), saved->height(), shown(candidate)));
        return;
    }
    const std::filesystem::path heatmap = folders.failures / std::format("{}-heatmap.png", name);
    writePng(heatmap, comparison.heatmap);
    const std::string counts =
        std::format("{} pixels, {} past the tolerance, at most {} steps", comparison.differingPixels,
                    comparison.pixelsOverTolerance, comparison.largestDifference);
    recordFailure(file, line,
                  std::format("{} differs from its reference: {}; picture: {}, heatmap: {}", name, counts,
                              shown(candidate), shown(heatmap)));
}

} // namespace test
