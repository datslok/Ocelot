#pragma once

#include "layout/layout_unit.h"

#include <algorithm>

namespace layout {

// Margins that adjoin, waiting to collapse into one (https://www.w3.org/TR/CSS2/box.html#collapsing-margins): the
// largest positive and the most negative, summed when they are placed; Chromium's MarginStrut.
struct MarginStrut {
    LayoutUnit positive;
    LayoutUnit negative;

    void append(LayoutUnit margin) {
        if (margin > LayoutUnit()) {
            positive = std::max(positive, margin);
        } else {
            negative = std::min(negative, margin);
        }
    }

    void append(const MarginStrut& other) {
        positive = std::max(positive, other.positive);
        negative = std::min(negative, other.negative);
    }

    LayoutUnit sum() const {
        return positive + negative;
    }
};

} // namespace layout
