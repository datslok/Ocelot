#pragma once

#include "app/launch_options.h"
#include "html/html_settings.h"

#include <optional>
#include <string>

namespace app {

// --headless <page> --dump dom <out> (docs/research/HEADLESS_DOM.md): the page read as a whole local file, parsed
// with the scripting flag off, its DOM written to out in html5lib's tree format (dom::printTree), as UTF-8 with LF.
// Gives what went wrong, naming the file, or nothing once the dump is written. Costs the page's bytes, mapped, one
// chunk of its text and its DOM; nothing runs after.
std::optional<std::string> dumpPage(const HeadlessRun& run, const html::HtmlSettings& settings);

} // namespace app
