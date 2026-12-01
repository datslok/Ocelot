#pragma once

#include "app/browser_settings.h"
#include "app/launch_options.h"
#include "layout/font_cache.h"

#include <optional>
#include <string>

namespace app {

// --headless <page> --dump dom|layout <out> (docs/research/HEADLESS_DOM.md, FIRST_LAYOUT.md): the page read as a
// whole local file, parsed with the scripting flag off, its DOM written to out in html5lib's tree format
// (dom::printTree) or its box tree as layout::printBoxTree, as UTF-8 with LF. Gives what went wrong, naming the file,
// or nothing once the dump is written. Costs the page's bytes, mapped, one chunk of its text, its DOM, and for layout
// its styles and boxes; nothing runs after.
// view-source:<page> dumps its source's document instead (app::readPage).
std::optional<std::string> dumpPage(const HeadlessRun& run, const BrowserSettings& settings);

// The same, a layout's text in the faces fonts gives (tests give Ahem), not the system's.
std::optional<std::string> dumpPage(const HeadlessRun& run, const BrowserSettings& settings,
                                    layout::FontFileSource& fonts);

} // namespace app
