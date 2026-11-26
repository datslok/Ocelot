#include "base/byte_view.h"
#include "base/pixel_buffer.h"
#include "platform/system_fonts.h"
#include "text/draw_glyph.h"
#include "text/flatten.h"
#include "text/font.h"
#include "text/glyph_cache.h"
#include "text/glyph_data.h"
#include "text/glyph_outline.h"
#include "text/mask_gamma.h"
#include "text/rasterizer.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

// glyph_benchmark: microseconds a glyph for each stage of drawing text, every glyph of DejaVu Sans and Segoe UI at
// four sizes and four phases, the median of several rounds (docs/architecture/rasterizer.md, "Speed"). A measuring
// tool, not the engine: it reads the OS clock directly, as the test runner does.

namespace {

constexpr int rounds = 5;
constexpr std::uint32_t sizes[] = {12, 16, 24, 48};

struct NamedFont {
    std::string name;
    std::vector<std::uint8_t> bytes;
};

std::vector<std::uint8_t> fileBytes(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::vector<NamedFont> benchmarkFonts() {
    std::vector<NamedFont> fonts;
    const std::filesystem::path dejaVu = std::filesystem::path(OCELOT_SOURCE_DIR) /
                                         "build/third_party/fonts/DejaVu/dejavu-sans-ttf-2.37/ttf/DejaVuSans.ttf";
    if (std::filesystem::exists(dejaVu)) {
        fonts.push_back({.name = "DejaVu Sans", .bytes = fileBytes(dejaVu)});
    }
    for (const platform::SystemFontFace& face : platform::listSystemFonts()) {
        std::string file = face.path.filename().string();
        std::ranges::transform(file, file.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (file == "segoeui.ttf") {
            fonts.push_back({.name = "Segoe UI", .bytes = fileBytes(face.path)});
        }
    }
    return fonts;
}

// The median over rounds of the seconds one run of work takes.
double medianSeconds(const std::function<void()>& work) {
    std::vector<double> seconds;
    for (int round = 0; round < rounds; ++round) {
        const auto start = std::chrono::steady_clock::now();
        work();
        seconds.push_back(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    }
    std::ranges::sort(seconds);
    return seconds[rounds / 2];
}

// One font at one size: each stage over every glyph in all four phases, in microseconds a glyph.
struct StageTimes {
    double outline = 0;
    double flatten = 0;
    double fill = 0;
    double blend = 0;
    double cacheHit = 0;
};

StageTimes measure(const text::Font& font, const text::GlyphData& glyphs, std::uint32_t pixels,
                   std::uint64_t& checksum) {
    const std::uint16_t glyphCount = glyphs.numGlyphs();
    const double drawn = static_cast<double>(glyphCount) * text::phaseCount;
    const double pixelsPerUnit = static_cast<double>(pixels) / font.head.unitsPerEm;

    // Each stage's input made once, so each is timed alone.
    std::vector<std::vector<text::PathSegment>> segments(glyphCount);
    std::vector<std::vector<text::RasterLine>> lines(glyphCount * std::size_t{text::phaseCount});
    std::vector<text::GlyphMask> masks(lines.size());
    text::GlyphOutline outline;
    text::Rasterizer rasterizer;
    for (std::uint16_t glyph = 0; glyph < glyphCount; ++glyph) {
        if (glyphs.outline(glyph, outline)) {
            text::appendSegments(outline, segments[glyph]);
        }
        for (std::uint8_t phase = 0; phase < text::phaseCount; ++phase) {
            const std::size_t at = std::size_t{glyph} * text::phaseCount + phase;
            const text::GlyphPlacement placement = {.pixelsPerUnit = pixelsPerUnit, .x = phase * 64};
            if (text::flatten(segments[glyph], placement, lines[at])) {
                (void)rasterizer.fill(lines[at], masks[at]);
            }
        }
    }

    StageTimes times;
    times.outline = medianSeconds([&] {
                        std::vector<text::PathSegment> scratch;
                        for (std::uint16_t glyph = 0; glyph < glyphCount; ++glyph) {
                            scratch.clear();
                            if (glyphs.outline(glyph, outline)) {
                                text::appendSegments(outline, scratch);
                            }
                            checksum += scratch.size();
                        }
                    }) /
                    glyphCount;
    times.flatten =
        medianSeconds([&] {
            std::vector<text::RasterLine> scratch;
            for (std::uint16_t glyph = 0; glyph < glyphCount; ++glyph) {
                for (std::int32_t phase = 0; phase < text::phaseCount; ++phase) {
                    (void)text::flatten(segments[glyph], {.pixelsPerUnit = pixelsPerUnit, .x = phase * 64}, scratch);
                    checksum += scratch.size();
                }
            }
        }) /
        drawn;
    times.fill = medianSeconds([&] {
                     text::GlyphMask scratch;
                     for (const std::vector<text::RasterLine>& glyphLines : lines) {
                         (void)rasterizer.fill(glyphLines, scratch);
                         checksum += scratch.coverage.size();
                     }
                 }) /
                 drawn;
    base::PixelBuffer picture(256, 256);
    const text::MaskGamma gamma(0, 1);
    times.blend = medianSeconds([&] {
                      for (const text::GlyphMask& mask : masks) {
                          text::drawGlyphMask(picture, mask, 64, 128, base::rgb(0xE8, 0xE8, 0xE8), gamma.table(7));
                      }
                      checksum += picture.pixel(70, 120);
                      picture.takeDamage();
                  }) /
                  drawn;
    text::GlyphCache cache(64 << 20);
    const auto keyOf = [&](std::uint16_t glyph, std::uint8_t phase) {
        return text::GlyphKey{.face = 0, .size = pixels * text::sizeUnitsPerPixel, .glyph = glyph, .phase = phase};
    };
    for (std::uint16_t glyph = 0; glyph < glyphCount; ++glyph) {
        for (std::uint8_t phase = 0; phase < text::phaseCount; ++phase) {
            cache.mask(keyOf(glyph, phase), glyphs, font.head.unitsPerEm);
        }
    }
    times.cacheHit = medianSeconds([&] {
                         for (std::uint16_t glyph = 0; glyph < glyphCount; ++glyph) {
                             for (std::uint8_t phase = 0; phase < text::phaseCount; ++phase) {
                                 checksum += cache.mask(keyOf(glyph, phase), glyphs, font.head.unitsPerEm).width;
                             }
                         }
                     }) /
                     drawn;
    return times;
}

} // namespace

int main() {
    const std::vector<NamedFont> fonts = benchmarkFonts();
    if (fonts.empty()) {
        std::printf("No fonts found: build once so DejaVu Sans is fetched.\n");
        return 1;
    }
    std::printf("Microseconds a glyph, median of %d rounds; every glyph, four phases (outline: once a glyph).\n\n",
                rounds);
    std::printf("%-12s %5s %7s %9s %8s %8s %8s %10s\n", "font", "px", "glyphs", "outline", "flatten", "fill", "blend",
                "cache hit");
    std::uint64_t checksum = 0;
    for (const NamedFont& named : fonts) {
        const auto font = text::openFont(base::ByteView(named.bytes));
        if (!font) {
            std::printf("%-12s could not be opened\n", named.name.c_str());
            continue;
        }
        const auto glyphs = text::GlyphData::read(*font);
        if (!glyphs) {
            std::printf("%-12s has no readable glyphs\n", named.name.c_str());
            continue;
        }
        for (std::uint32_t pixels : sizes) {
            const StageTimes times = measure(*font, *glyphs, pixels, checksum);
            std::printf("%-12s %5u %7u %9.2f %8.2f %8.2f %8.2f %10.3f\n", named.name.c_str(), pixels,
                        glyphs->numGlyphs(), times.outline * 1e6, times.flatten * 1e6, times.fill * 1e6,
                        times.blend * 1e6, times.cacheHit * 1e6);
        }
    }
    // Printed so no stage's work can be optimised away.
    std::printf("\n(checksum %llu)\n", static_cast<unsigned long long>(checksum));
    return 0;
}
