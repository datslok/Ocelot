#include "png_reader.h"

#include "base/crc32.h"
#include "compression/zlib.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <string_view>
#include <vector>

namespace test {

namespace {

// PNG §5.2.
constexpr std::array<std::uint8_t, 8> signature = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};

using Error = std::unexpected<std::string>;

std::uint32_t bigEndian32(std::span<const std::uint8_t> bytes) {
    return std::uint32_t{bytes[0]} << 24 | std::uint32_t{bytes[1]} << 16 | std::uint32_t{bytes[2]} << 8 | bytes[3];
}

struct Chunk {
    std::string type;
    std::span<const std::uint8_t> data;
};

// PNG §5.3: length, type, data, CRC of type and data; every chunk up to IEND.
std::expected<std::vector<Chunk>, std::string> readChunks(std::span<const std::uint8_t> file) {
    if (file.size() < signature.size() || !std::equal(signature.begin(), signature.end(), file.begin())) {
        return Error("no PNG signature");
    }
    std::vector<Chunk> chunks;
    std::size_t at = signature.size();
    while (chunks.empty() || chunks.back().type != "IEND") {
        if (file.size() - at < 12) {
            return Error(std::format("a chunk cut short at byte {}", at));
        }
        const std::uint32_t length = bigEndian32(file.subspan(at, 4));
        if (length > file.size() - at - 12) {
            return Error(std::format("a chunk of {} bytes past the file's end at byte {}", length, at));
        }
        const auto typeAndData = file.subspan(at + 4, 4 + std::size_t{length});
        if (base::crc32(typeAndData) != bigEndian32(file.subspan(at + 8 + length, 4))) {
            return Error(std::format("a wrong CRC at byte {}", at));
        }
        chunks.push_back(
            {.type = std::string(typeAndData.begin(), typeAndData.begin() + 4), .data = typeAndData.subspan(4)});
        at += 12 + std::size_t{length};
    }
    if (at != file.size()) {
        return Error("bytes after IEND");
    }
    return chunks;
}

// RFC 1950's header, stored blocks only (RFC 1951 §3.2.4), then the Adler-32 of what they held.
std::expected<std::vector<std::uint8_t>, std::string> unzlibStored(std::span<const std::uint8_t> stream) {
    if (stream.size() < 6 || stream[0] != 0x78 || (stream[0] * 256 + stream[1]) % 31 != 0 || (stream[1] & 0x20) != 0) {
        return Error("not a zlib stream without a dictionary");
    }
    std::vector<std::uint8_t> out;
    std::size_t at = 2;
    bool final = false;
    while (!final) {
        if (stream.size() - at < 5) {
            return Error("a deflate block cut short");
        }
        const std::uint8_t header = stream[at];
        final = (header & 1) != 0;
        if ((header >> 1 & 3) != 0) {
            return Error("a compressed deflate block: only stored ones are read");
        }
        const std::size_t length = stream[at + 1] | std::size_t{stream[at + 2]} << 8;
        const std::size_t complement = stream[at + 3] | std::size_t{stream[at + 4]} << 8;
        if ((length ^ complement) != 0xFFFF) {
            return Error("a stored block's LEN and NLEN disagree");
        }
        at += 5;
        if (length > stream.size() - at) {
            return Error("a stored block past the stream's end");
        }
        out.insert(out.end(), stream.begin() + static_cast<std::ptrdiff_t>(at),
                   stream.begin() + static_cast<std::ptrdiff_t>(at + length));
        at += length;
    }
    if (stream.size() - at != 4) {
        return Error("no Adler-32, or bytes after it");
    }
    if (compression::adler32(out) != bigEndian32(stream.subspan(at, 4))) {
        return Error("a wrong Adler-32");
    }
    return out;
}

} // namespace

std::expected<base::PixelBuffer, std::string> readOurPng(std::span<const std::uint8_t> file) {
    const auto chunks = readChunks(file);
    if (!chunks) {
        return Error(chunks.error());
    }
    // PNG §11.2.1: IHDR first, 13 bytes; ours are 8-bit RGB (2), deflate (0), filter 0, no interlacing.
    if (chunks->front().type != "IHDR" || chunks->front().data.size() != 13) {
        return Error("no IHDR first");
    }
    const auto header = chunks->front().data;
    const std::uint32_t width = bigEndian32(header.subspan(0, 4));
    const std::uint32_t height = bigEndian32(header.subspan(4, 4));
    if (header[8] != 8 || header[9] != 2 || header[10] != 0 || header[11] != 0 || header[12] != 0) {
        return Error("not 8-bit RGB without interlacing");
    }
    if (width == 0 || height == 0 || width > base::maxPixelBufferSide || height > base::maxPixelBufferSide) {
        return Error(std::format("a size of {} by {}", width, height));
    }
    std::vector<std::uint8_t> stream;
    for (const Chunk& chunk : *chunks) {
        if (chunk.type == "IDAT") {
            stream.insert(stream.end(), chunk.data.begin(), chunk.data.end());
        }
    }
    const auto raw = unzlibStored(stream);
    if (!raw) {
        return Error(raw.error());
    }
    const std::size_t rowBytes = 1 + 3 * std::size_t{width};
    if (raw->size() != rowBytes * height) {
        return Error(std::format("{} bytes of rows, not {}", raw->size(), rowBytes * height));
    }
    base::PixelBuffer picture(static_cast<int>(width), static_cast<int>(height));
    for (std::uint32_t y = 0; y < height; ++y) {
        const auto row = std::span(*raw).subspan(y * rowBytes, rowBytes);
        if (row[0] != 0) {
            return Error(std::format("row {} filtered: only filter 0 is read", y));
        }
        const auto pixels = picture.changeRow(0, static_cast<int>(y), static_cast<int>(width));
        for (std::uint32_t x = 0; x < width; ++x) {
            pixels[x] = base::rgb(row[1 + 3 * x], row[2 + 3 * x], row[3 + 3 * x]);
        }
    }
    return picture;
}

} // namespace test
