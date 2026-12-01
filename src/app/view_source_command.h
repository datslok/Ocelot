#pragma once

#include "app/picture.h"
#include "core/command_registry.h"
#include "html/html_settings.h"

#include <optional>
#include <string>

namespace app {

/*
 * view-source: toggles the window between the page at address and its source (view-source:<file>), the file read
 * again each time as the source itself is (docs/research/VIEW_SOURCE.md); Ctrl+U runs it. A file that cannot be read
 * keeps what is shown. Without an address there is nothing to toggle. The picture and settings must outlive every
 * command run. Cost: one read and parse of the file a run.
 */
void addViewSourceCommand(core::CommandRegistry& registry, Picture& picture, std::optional<std::string> address,
                          const html::HtmlSettings& settings);

} // namespace app
