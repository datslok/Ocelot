#pragma once

#include "ahem_font_files.h"

#include "css/style_resolver.h"
#include "css/style_settings.h"
#include "dom/document.h"
#include "layout/box_tree.h"
#include "layout/font_cache.h"
#include "layout/fragment.h"

#include <string_view>

namespace test {

// A page parsed, styled and laid out in a viewport, every face Ahem (tests/ahem_font_files.h), everything its
// fragments point to kept alive with them.
class LaidOutPage {
public:
    explicit LaidOutPage(std::u16string_view markup, int width = 800, int height = 600);
    LaidOutPage(const LaidOutPage&) = delete;
    LaidOutPage& operator=(const LaidOutPage&) = delete;

    dom::Document document;
    css::StyleSettings settings;
    css::StyleResolver resolver;
    AhemFontFiles files;
    layout::FontCache fonts;
    layout::BoxTree tree;
    layout::Fragment viewport;
};

} // namespace test
