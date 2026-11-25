#include "test.h"

#include "base/rect.h"

#include <climits>

using base::Rect;

TEST(rectEdgesAndEmptiness) {
    const Rect rect{.x = 10, .y = 20, .width = 30, .height = 40};
    CHECK_EQUAL(rect.right(), 40);
    CHECK_EQUAL(rect.bottom(), 60);
    CHECK(!rect.isEmpty());
    CHECK((Rect{.x = 5, .y = 5, .width = 0, .height = 9}.isEmpty()));
    CHECK((Rect{.x = 5, .y = 5, .width = 9, .height = -1}.isEmpty()));
    CHECK_EQUAL(base::area(rect), 1200);
}

TEST(rectIntersection) {
    const Rect a{.x = 0, .y = 0, .width = 10, .height = 10};
    CHECK_EQUAL(base::intersection(a, Rect{.x = 5, .y = 6, .width = 10, .height = 10}),
                (Rect{.x = 5, .y = 6, .width = 5, .height = 4}));
    CHECK_EQUAL(base::intersection(a, Rect{.x = 2, .y = 2, .width = 3, .height = 3}),
                (Rect{.x = 2, .y = 2, .width = 3, .height = 3}));
    // Apart, or only sharing an edge: nothing in common.
    CHECK(base::intersection(a, Rect{.x = 20, .y = 0, .width = 5, .height = 5}).isEmpty());
    CHECK(base::intersection(a, Rect{.x = 10, .y = 0, .width = 5, .height = 5}).isEmpty());
}

TEST(rectBoundingBoxIgnoresEmpty) {
    const Rect a{.x = 0, .y = 0, .width = 10, .height = 10};
    const Rect b{.x = 20, .y = 5, .width = 5, .height = 30};
    CHECK_EQUAL(base::boundingBox(a, b), (Rect{.x = 0, .y = 0, .width = 25, .height = 35}));
    CHECK_EQUAL(base::boundingBox(a, Rect{.x = 100, .y = 100, .width = 0, .height = 0}), a);
    CHECK_EQUAL(base::boundingBox(Rect{}, b), b);
}

TEST(rectTouchingCountsAsAdjacent) {
    const Rect a{.x = 0, .y = 0, .width = 10, .height = 10};
    CHECK(base::overlapsOrTouches(a, Rect{.x = 10, .y = 0, .width = 5, .height = 5}));
    CHECK(base::overlapsOrTouches(a, Rect{.x = 5, .y = 5, .width = 5, .height = 5}));
    CHECK(!base::overlapsOrTouches(a, Rect{.x = 11, .y = 0, .width = 5, .height = 5}));
    // Corners meeting at one point are not adjacent: their bounding box would cover two empty quarters.
    CHECK(!base::overlapsOrTouches(a, Rect{.x = 10, .y = 10, .width = 5, .height = 5}));
    CHECK(!base::overlapsOrTouches(a, Rect{}));
}

// Rects will come from page layout, which is untrusted: edges past INT_MAX saturate instead of wrapping.
TEST(rectEdgesSaturate) {
    const Rect far{.x = INT_MAX - 5, .y = 0, .width = 100, .height = 10};
    CHECK_EQUAL(far.right(), INT_MAX);
    CHECK_EQUAL(base::intersection(far, Rect{.x = INT_MAX - 10, .y = 0, .width = 8, .height = 10}),
                (Rect{.x = INT_MAX - 5, .y = 0, .width = 3, .height = 10}));
    CHECK_EQUAL(base::intersection(far, far), far);
    const Rect box = base::boundingBox(Rect{.x = INT_MIN, .y = 0, .width = 1, .height = 1}, far);
    CHECK_EQUAL(box.x, INT_MIN);
    CHECK_EQUAL(box.width, INT_MAX);
}
