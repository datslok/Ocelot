#pragma once

#include <string>
#include <string_view>

namespace test {

// The page laid out in a viewport, every face Ahem (tests/ahem_font_files.h), and printed with each box's place and
// size and each text run's, as --dump layout prints them.
std::string layoutOf(std::u16string_view markup, int width = 800, int height = 600);

} // namespace test
