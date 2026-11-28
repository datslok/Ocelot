#include "html/html_settings.h"

#include <algorithm>

namespace html {

// The fallback is offered as a choice among fallbackEncodings, so it is seen as its place in that list. An encoding
// set in code outside the list is shown as the first, windows-1252.
void visit(HtmlSettings& settings, core::SettingsVisitor& visitor) {
    const auto found = std::ranges::find(fallbackEncodings, settings.fallbackEncoding);
    int index = found == fallbackEncodings.end() ? 0 : static_cast<int>(found - fallbackEncodings.begin());
    visitor.choice("Fallback encoding", index, fallbackEncodingNames);
    settings.fallbackEncoding = fallbackEncodings.at(static_cast<std::size_t>(index));
}

} // namespace html
