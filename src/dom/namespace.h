#pragma once

#include <cstdint>

namespace dom {

// The namespaces the HTML parser gives elements and attributes (https://infra.spec.whatwg.org/#namespaces), and none
// for an attribute without one. Any other namespace comes only from script (createElementNS), so it waits for JS.
enum class Namespace : std::uint8_t { none, html, mathml, svg, xlink, xml, xmlns };

} // namespace dom
