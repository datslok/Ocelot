#pragma once

#include "base/pixel_buffer.h"

#include <cstdint>
#include <expected>
#include <span>
#include <string>

namespace test {

// Reads back the PNGs image::encodePng writes: 8-bit RGB, no interlacing, filter 0 rows, IDAT holding a zlib stream of
// stored deflate blocks. Anything else, or a wrong length or checksum, is an error naming what. For reference
// pictures only, until the image/ layer has a PNG decoder with inflate (phase 4).
std::expected<base::PixelBuffer, std::string> readOurPng(std::span<const std::uint8_t> file);

} // namespace test
