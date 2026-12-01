#pragma once

#include "dom/document.h"
#include "html/html_settings.h"

#include <optional>
#include <string>
#include <string_view>

namespace app {

/*
 * A saved page read as a whole local file and parsed into document with the scripting flag off: there is no JS, and a
 * document without a browsing context has scripting disabled
 * (https://html.spec.whatwg.org/multipage/webappapis.html#concept-n-noscript), so noscript holds markup. Gives what
 * went wrong, naming the file, or nothing. Costs the page's bytes, mapped while it parses, and its DOM.
 * view-source:<file> (docs/research/VIEW_SOURCE.md) reads the file the same way and decodes it as parsing would, but
 * gives its text as html::buildSourceDocument's document; the text costs 2 bytes a character.
 */
std::optional<std::string> readPage(const std::string& address, const html::HtmlSettings& settings,
                                    dom::Document& document);

// The other view of an address: view-source:<file> for a file, the file for view-source:<file>.
std::string toggledViewSource(std::string_view address);

} // namespace app
