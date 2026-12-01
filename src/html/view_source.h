#pragma once

#include "dom/document.h"

#include <string>

namespace html {

/*
 * View source's document (docs/research/VIEW_SOURCE.md): html, a head whose meta supports both colour schemes, and a
 * body holding a pre with source as one text, built rather than parsed, so markup shows as text and the first line feed
 * stays. No spec defines it; Chromium, Firefox and Ladybird each generate one, laid out and painted as any page.
 * document is empty.
 */
void buildSourceDocument(std::u16string source, dom::Document& document);

} // namespace html
