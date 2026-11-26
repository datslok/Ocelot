#pragma once

#include "core/settings_file.h"

#include <vector>

namespace test {

// tests.exe --set key=value, as ocelot.exe takes it: settings for tests that draw for the eye to try other values
// (eye_text_test.cpp), never for tests that check.
void setTestSettings(std::vector<core::SettingEntry> entries);
const std::vector<core::SettingEntry>& testSettings();

} // namespace test
