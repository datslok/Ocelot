#include "test.h"

#include "base/damage.h"
#include "base/rect.h"

#include <vector>

using base::Damage;
using base::Rect;

TEST(damageStartsEmptyAndTakeClears) {
    Damage damage;
    CHECK(damage.isEmpty());
    damage.add(Rect{.x = 1, .y = 2, .width = 3, .height = 4});
    CHECK(!damage.isEmpty());
    CHECK_EQUAL(damage.take(), (std::vector<Rect>{{.x = 1, .y = 2, .width = 3, .height = 4}}));
    CHECK(damage.isEmpty());
    CHECK(damage.take().empty());
}

TEST(damageIgnoresEmptyRects) {
    Damage damage;
    damage.add(Rect{.x = 1, .y = 2, .width = 0, .height = 4});
    CHECK(damage.isEmpty());
}

TEST(damageKeepsApartRectsApart) {
    Damage damage;
    damage.add(Rect{.x = 0, .y = 0, .width = 10, .height = 10});
    damage.add(Rect{.x = 100, .y = 100, .width = 10, .height = 10});
    CHECK_EQUAL(damage.take(), (std::vector<Rect>{{.x = 0, .y = 0, .width = 10, .height = 10},
                                                  {.x = 100, .y = 100, .width = 10, .height = 10}}));
}

TEST(damageMergesOverlappingAndTouching) {
    Damage damage;
    damage.add(Rect{.x = 0, .y = 0, .width = 10, .height = 10});
    damage.add(Rect{.x = 10, .y = 0, .width = 10, .height = 10});
    CHECK_EQUAL(damage.take(), (std::vector<Rect>{{.x = 0, .y = 0, .width = 20, .height = 10}}));
}

// A rect bridging two kept apart merges all three, and the merged box is checked again against the rest.
TEST(damageMergesChains) {
    Damage damage;
    damage.add(Rect{.x = 0, .y = 0, .width = 10, .height = 10});
    damage.add(Rect{.x = 30, .y = 0, .width = 10, .height = 10});
    damage.add(Rect{.x = 0, .y = 50, .width = 40, .height = 10});
    damage.add(Rect{.x = 5, .y = 5, .width = 30, .height = 1});
    CHECK_EQUAL(damage.take(), (std::vector<Rect>{{.x = 0, .y = 50, .width = 40, .height = 10},
                                                  {.x = 0, .y = 0, .width = 40, .height = 10}}));
}

TEST(damagePastTheLimitBecomesOneBox) {
    Damage damage;
    for (int index = 0; index < Damage::maxRects; ++index) {
        damage.add(Rect{.x = index * 20, .y = 0, .width = 10, .height = 10});
    }
    CHECK_EQUAL(damage.take().size(), Damage::maxRects);
    for (int index = 0; index <= Damage::maxRects; ++index) {
        damage.add(Rect{.x = index * 20, .y = 0, .width = 10, .height = 10});
    }
    CHECK_EQUAL(damage.take(),
                (std::vector<Rect>{{.x = 0, .y = 0, .width = Damage::maxRects * 20 + 10, .height = 10}}));
}
