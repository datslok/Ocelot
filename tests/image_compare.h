#pragma once

#include "base/pixel_buffer.h"

#include <cstddef>
#include <cstdint>

namespace test {

// How close a picture must be to its reference, from GameEngine's image_compare: no channel off by more than
// maxStepDifference, and at most maxDifferingShare of the pixels different at all (a whole picture one step brighter
// is a change, not rounding). One step allows for pow giving another table byte on another machine.
struct ImageTolerance {
    std::uint32_t maxStepDifference = 1;
    double maxDifferingShare = 0.001;
};

struct ImageComparison {
    // Same width and height; nothing else is compared otherwise.
    bool sameSize = false;
    // The most any channel of any pixel is off.
    std::uint32_t largestDifference = 0;
    std::size_t differingPixels = 0;
    std::size_t pixelsOverTolerance = 0;
    bool passes = false;
    // The size of the pictures: black where they agree, yellow where within tolerance, red beyond it.
    base::PixelBuffer heatmap;
};

ImageComparison compareImages(const base::PixelBuffer& reference, const base::PixelBuffer& candidate,
                              const ImageTolerance& tolerance = {});

} // namespace test
