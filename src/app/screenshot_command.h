#pragma once

#include "app/picture.h"
#include "core/command_registry.h"

namespace app {

/*
 * screenshot <file>: saves the window's picture as a PNG, from the pixel buffer, never the screen, so a hidden or
 * covered window gives the same file (docs/research/CLOCK_HEADLESS.md, "Screenshots"). A relative name is in the
 * folder the browser started in. Changes not yet painted (a colour scheme set by an earlier command) are painted
 * first. The picture must outlive every command run.
 */
void addScreenshotCommand(core::CommandRegistry& registry, Picture& picture);

} // namespace app
