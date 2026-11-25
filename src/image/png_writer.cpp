#include "image/png_writer.h"

#include "base/crc32.h"
#include "compression/zlib.h"

#include <array>
#include <cstddef>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace image {

namespace {

// PNG §5.2: the eight bytes every PNG starts with.
constexpr std::array<std::uint8_t, 8> signature = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};

void appendBigEndian32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8) {
        out.push_back(static_cast<std::uint8_t>(value >> shift));
    }
}

// PNG §5.3: length, type, data, then the CRC of type and data.
void appendChunk(std::vector<std::uint8_t>& out, std::string_view type, std::span<const std::uint8_t> data) {
    appendBigEndian32(out, static_cast<std::uint32_t>(data.size()));
    const std::size_t typeStart = out.size();
    out.insert(out.end(), type.begin(), type.end());
    out.insert(out.end(), data.begin(), data.end());
    appendBigEndian32(out, base::crc32(std::span(out).subspan(typeStart)));
}

// PNG §11.2.1 IHDR: width, height, bit depth 8, colour type 2 (RGB), compression 0, filter 0, no interlacing.
std::vector<std::uint8_t> header(const base::PixelBuffer& buffer) {
    std::vector<std::uint8_t> data;
    appendBigEndian32(data, static_cast<std::uint32_t>(buffer.width()));
    appendBigEndian32(data, static_cast<std::uint32_t>(buffer.height()));
    data.insert(data.end(), {8, 2, 0, 0, 0});
    return data;
}

// PNG §7.2 and §9: each row led by its filter type, 0 (none), then red, green, blue per pixel.
std::vector<std::uint8_t> rows(const base::PixelBuffer& buffer) {
    std::vector<std::uint8_t> raw;
    raw.reserve(static_cast<std::size_t>(buffer.height()) * (1 + 3 * static_cast<std::size_t>(buffer.width())));
    for (int y = 0; y < buffer.height(); ++y) {
        raw.push_back(0);
        for (const base::Pixel pixel : buffer.row(y)) {
            raw.push_back(static_cast<std::uint8_t>(pixel >> 16));
            raw.push_back(static_cast<std::uint8_t>(pixel >> 8));
            raw.push_back(static_cast<std::uint8_t>(pixel));
        }
    }
    return raw;
}

} // namespace

std::vector<std::uint8_t> encodePng(const base::PixelBuffer& buffer) {
    if (buffer.width() == 0 || buffer.height() == 0) {
        throw std::invalid_argument("A PNG needs at least one pixel; the buffer is " + std::to_string(buffer.width()) +
                                    " by " + std::to_string(buffer.height()));
    }
    const std::vector<std::uint8_t> pixels = compression::zlibStored(rows(buffer));
    std::vector<std::uint8_t> png(signature.begin(), signature.end());
    png.reserve(signature.size() + 3 * 12 + 13 + pixels.size());
    appendChunk(png, "IHDR", header(buffer));
    appendChunk(png, "IDAT", pixels);
    appendChunk(png, "IEND", {});
    return png;
}

} // namespace image
