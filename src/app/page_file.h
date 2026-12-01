#pragma once

#include "dom/document.h"
#include "html/html_settings.h"

#include <optional>
#include <string>

namespace app {

/*
 * A saved page read as a whole local file and parsed into document with the scripting flag off: there is no JS, and a
 * document without a browsing context has scripting disabled
 * (https://html.spec.whatwg.org/multipage/webappapis.html#concept-n-noscript), so noscript holds markup. Gives what
 * went wrong, naming the file, or nothing. Costs the page's bytes, mapped while it parses, and its DOM.
 */
std::optional<std::string> readPage(const std::string& path, const html::HtmlSettings& settings,
                                    dom::Document& document);

} // namespace app
