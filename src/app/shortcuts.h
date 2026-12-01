#pragma once

#include "platform/input.h"

#include <string_view>

namespace app {

/*
 * Keyboard shortcuts: a key pressed with exactly a shortcut's modifiers runs its command line (CLAUDE.md rule 11).
 * Letters are matched by the letter the layout puts on the key, ignoring case, as Firefox; SDL gives non-Latin
 * layouts' letter keys the US letters, so Ctrl+U works there as in Chromium and Firefox (docs/research/VIEW_SOURCE.md,
 * "The shortcut"); held, it runs once, as Chromium. Scrolling keys (arrows, PageUp, PageDown, Home, End, Space) are
 * matched by their place and run again while held (docs/research/SCROLLING.md). The command line a key press runs,
 * or nothing.
 */
std::string_view shortcutCommand(const platform::KeyEvent& key);

} // namespace app
