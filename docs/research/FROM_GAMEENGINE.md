# Taken from GameEngine

What the browser keeps from GameEngine's workflow (`E:\Code\GameEngine`), how it changes here, and why. Read from its `CLAUDE.md`, skills, hooks and build log on Nov 25, 2026.

| From GameEngine | Here | Why |
|---|---|---|
| Golden images, per GPU, which went stale (they predate TAA) | Reference pages drawn by the **CPU rasterizer**: the same pixels on every machine, so references are shared, checked by CI (and by Linux CI once ported), cheap to save again | Kept as the reference after the GPU rasterizer exists |
| Games run headless | The engine below `platform/` runs headless; `--headless <page> --dump dom\|layout\|png` (Ladybird's test runner works so) | Tests and CI without a window or GPU |
| Deterministic 120 Hz ticks | A clock interface, real or fake, read by timers, animations and `Date.now()` | Script and animation tests that never flake |
| `drive-game` skill, hidden copy on port 47620, Stop hook | `drive-browser`, the same, on the pipe `claude` instead of a port (`docs/research/SETTINGS_COMMANDS.md`) | "Does this page look right" is the browser's main check |
| Claude Code hooks: forbidden flags, commits on `main`, costly runs ask first, leftover copies, vanished doc facts | The same, in phase 0; test262 and full WPT are the costly runs | Rules a script checks hold; rules in prose drift |
| Docs test (917 lines of C++ in the test suite: layers, budgets, prose length, roadmap lines, paths, index, 12-word repeats, a warnings report), `Covers:` lines, the docs reminder, the vanished-facts hook, `docs-review` skill | The same checks in `tools/docs_check.py`, run by the suite, CI and hooks without a build; a `compact-docs` skill for the procedure GameEngine kept spread across CLAUDE.md | GameEngine added budgets late: phase 19 cut CLAUDE.md from 103 KB to 5.5 KB, README from 68 to 12.5 KB, ROADMAP from 85 to 43 KB. Here they hold from the first commit |
| Hot code at `-O2` in debug (cloth, BC7, sky bake: unusable unoptimised) | Planned for the JS interpreter, the rasterizer, inflate | Debug builds that can still load real pages |
| F4 CPU stages and GPU timestamps | F4 overlay: style, layout, paint, raster per frame | "Fast" stays a number |
| CRLF sources and a hook converting bare LF (MSYS `sed -i` silently wrote LF) | **LF everywhere** via `.gitattributes`, no hook | Linux is a target; a whole class of slip gone |
| A struct filled by position broke the GPU test runner when a field was added in the middle | Designated initializers only | The compiler catches it |
