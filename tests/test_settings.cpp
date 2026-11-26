#include "test_settings.h"

#include <utility>

namespace test {

namespace {

std::vector<core::SettingEntry> settings;

} // namespace

void setTestSettings(std::vector<core::SettingEntry> entries) {
    settings = std::move(entries);
}

const std::vector<core::SettingEntry>& testSettings() {
    return settings;
}

} // namespace test
