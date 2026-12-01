#pragma once

#include "platform/input.h"

#include <string_view>

namespace app {

/*
 * Keyboard shortcuts: a key pressed with exactly a shortcut's modifiers runs its command (CLAUDE.md rule 11), matched
 * by the letter the layout puts on the key, ignoring case, as Firefox; SDL gives non-Latin layouts' letter keys the
 * US letters, so Ctrl+U works there as in Chromium and Firefox (docs/research/VIEW_SOURCE.md, "The shortcut"). A
 * held key runs it once, as Chromium. The command a key press runs, or nothing.
 */
std::string_view shortcutCommand(const platform::KeyEvent& key);

} // namespace app
