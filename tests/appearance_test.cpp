#include "test.h"

#include "app/appearance.h"

TEST(darkIsTheDefaultScheme) {
    CHECK(app::AppearanceSettings{}.colorScheme == css::ColorScheme::dark);
}
