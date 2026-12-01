#pragma once

#include "app/picture.h"
#include "app/scroll_settings.h"
#include "core/command_registry.h"

namespace app {

/*
 * Scrolling the page shown (docs/research/SCROLLING.md), as far as it goes in each direction (PageView::scrollTo):
 *   scroll-to <x> <y>                                  the page point x, y in px to the window's top-left
 *   scroll-by <dx> <dy>                                by px, right and down positive
 *   scroll <up|down|left|right> <line|page|document>  a line (the settings' step), a page (the settings' share of
 *                                                      the window, at least 1 px, as Chromium's page step) or to the
 * end Each replies with where the page is scrolled to. Keys and the wheel only turn into these. The picture and
 * settings must outlive every command run.
 */
void addScrollCommands(core::CommandRegistry& registry, Picture& picture, const ScrollSettings& settings);

} // namespace app
