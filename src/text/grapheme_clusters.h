#pragma once

namespace text {

/*
 * Whether a character joins the cluster of the character before it, as HarfBuzz forms clusters from UAX #29's
 * grapheme rules (hb_set_unicode_props in hb-ot-shape.cc): a mark (Mn, Mc, Me); ZWJ, and an Extended_Pictographic
 * right after one; an emoji modifier; a regional indicator after one that started its cluster, so flags pair up;
 * U+FF9E, U+FF9F and tags. Never ASCII, a letter but Lm, or Zs. previous is 0 at the start of a run.
 */
bool continuesCluster(char32_t codePoint, char32_t previous, bool previousContinues);

} // namespace text
