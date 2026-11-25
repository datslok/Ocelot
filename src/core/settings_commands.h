#pragma once

#include "core/command_registry.h"
#include "core/settings_file.h"

namespace core {

/*
 * The commands that read and change settings by their keys in settings.cfg:
 *   set <key> <value>, set <key>=<value>   one setting live; text as typed, no quotes needed
 *   get [key or group]                     values
 *   list [key or group]                    values with what each takes, and which are read only at start-up
 *   reset <key, group or all>              defaults, leaving start-up fields as they are
 *   save-settings                          writes the file
 * A group's name must end at a dot: "window" names window.zoom, "win" names nothing. The settings stay where they
 * are, so they must outlive the registry.
 */
void addSettingsCommands(CommandRegistry& registry, SavedSettings& saved);

} // namespace core
