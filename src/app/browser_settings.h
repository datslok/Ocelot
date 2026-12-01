#pragma once

#include "app/appearance.h"
#include "app/headless_settings.h"
#include "app/paragraph_view.h"
#include "core/settings_visitor.h"
#include "css/style_settings.h"
#include "html/html_settings.h"
#include "platform/command_pipe.h"
#include "platform/window.h"
#include "text/text_settings.h"

namespace app {

// Every system's settings, one group each: the tree settings.cfg, --set and the settings commands walk.
struct BrowserSettings {
    platform::CommandPipeSettings commands;
    platform::WindowSettings window;
    AppearanceSettings appearance;
    ParagraphSettings paragraph;
    text::TextSettings text;
    html::HtmlSettings html;
    css::StyleSettings style;
    HeadlessSettings headless;
};

// The walk over the settings, which must outlive it.
core::SettingsWalk walkOf(BrowserSettings& settings);

} // namespace app
