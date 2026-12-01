# Tab stops

How a preserved tab is laid out: the spec, Chromium, Firefox and Ladybird, and what Ocelot takes. Read from each engine's main branch.

## The spec

- **[CSS Text 3 §4.2 `tab-size`](https://drafts.csswg.org/css-text-3/#tab-size-property):** `<number [0,∞]> | <length [0,∞]>`, initial `8`, inherited, applies to text. A number is "a multiple of the advance width of the space character (U+0020) of the nearest block container ancestor of the preserved tab, including its associated letter-spacing and word-spacing". The `<length>` values are at risk.
- **[§4.1.2 Phase II](https://drafts.csswg.org/css-text-3/#white-space-phase-2), the [tab stop](https://drafts.csswg.org/css-text-3/#tab-stop):** with a tab size of zero, preserved tabs are not rendered. Otherwise each is "a horizontal shift that lines up the start edge of the next glyph with the next tab stop. If this distance is less than 0.5ch, then the subsequent tab stop is used instead. Tab stops occur at points that are multiples of the tab size from the starting content edge of the preserved tab's nearest block container ancestor." Whose `ch` is not said.
- **§7.1:** justification keeps tab stops lined up. WPT: `tab-stop-threshold-001…006`, `tab-size-spacing-001…003`, `tab-size-block-ancestor`.

## The engines

| | Chromium (LayoutNG) | Firefox | Ladybird (Rust layout) |
|---|---|---|---|
| Where | `LineBreaker::HandleControlItem`: a tab is its own control item, never shaped; `ShapeResult::CreateForTabulationCharacters` | `nsTextFrame.cpp`: `CalcTabWidths` stores each tab's width (`TabWidthStore`), applied as spacing after it | `inline_level_iterator.rs` `advances_of_tabs`, placed again once the line position is known (`place_tabs_at_line_position`) |
| Measured from | The block's content edge: the line position starts at `text-indent`, start floats added | The block's content edge (`GetCurrentFrameInlineDistanceFromBlock`), indent and floats included | The block's content edge, past start floats and indent |
| Tab size | n × (space + letter- + word-spacing) of the **block's** font (`InlineNode::FontForTab`) | n × the same of the **containing block's** font that has U+0020 | The **block's** first available font |
| Too close | Under **half a space** (`Font::TabWidth`), not 0.5ch | Under **0.5ch** of the tab's own font (`GetMinTabAdvanceAppUnits`) | Under **0.5ch** of the block's font |
| In a run | Only the first tab depends on the position; the rest take the whole size | Each tab to its own stop | Each tab to its own stop |
| Painted | The space glyph at the tab's advance | No glyph, an advance only | A spacer glyph that paints nothing |

All three lay tabs out in logical order while breaking lines, before bidi reordering.

## View source's tab size

- **Chromium:** `core/css/view-source.css` sets `tab-size: 4` on its table (each source line a cell), down from 8 in [codereview 1845923002](https://codereview.chromium.org/1845923002).
- **Firefox:** `nsHtml5ViewSourceUtils::NewBodyAttributes()` adds an inline `style="tab-size: N"`, N the pref `view_source.tab_size`, 4 by default; `viewsource.css` has none.
- **Ladybird:** none, so 8.

## What Ocelot takes

- **Tabs skipped by the shaper's output and measured while lines fill**, as Chromium and Ladybird: a tab draws no glyph (Firefox's and Ladybird's way, nothing to paint), and its width is the shift to the next stop from the block's content edge, which is the line's start until `text-indent` and floats exist.
- **The spec's 0.5ch, in the block's font** (Ladybird's), over Chromium's half a space; the tab size from the block's space advance, as all three. A run of tabs takes a stop each, as Firefox and Ladybird.
- **Cost:** the tabs' positions kept once per block; measuring a line walks only the tabs on it, so text without tabs costs nothing more.
