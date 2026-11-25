#pragma once

#include "base/pixel_buffer.h"

#include <cstdint>
#include <vector>

namespace image {

// The buffer as a PNG file (https://www.w3.org/TR/png-3/): 8-bit RGB (colour type 2), no interlacing, filter 0 on
// every row, all rows in one IDAT of stored deflate blocks, so the file is exact and quick to write but not
// compressed (docs/research/CLOCK_HEADLESS.md, "Screenshots"). Throws std::invalid_argument for an empty buffer,
// which PNG cannot hold.
std::vector<std::uint8_t> encodePng(const base::PixelBuffer& buffer);

} // namespace image
