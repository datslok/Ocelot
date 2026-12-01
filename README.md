# Ocelot

Ocelot is a web browser written from scratch in C++23: its own HTML, CSS, layout, painting, networking and JavaScript engine. Fast and capable, with a built-in ad blocker and plugins written in JavaScript.

- [ROADMAP.md](ROADMAP.md): what is built and what comes next
- [docs/research/BROWSER_PLAN.md](docs/research/BROWSER_PLAN.md): how it is designed and why
- [docs/INDEX.md](docs/INDEX.md): every doc

Status: phases 0 (foundations), 1 (text) and 2 (HTML) done, phase 3 (CSS and the first layout) under way. `ocelot.exe page.html` shows a saved page in a window, styled by HTML's default rules, laid out in blocks and lines and drawn by its own font engine, and takes commands until it is closed or told to quit; `--headless` writes a saved page's DOM tree or layout.

## Requirements

Windows with **MSYS2** (UCRT64): GCC with C++23, CMake, Ninja, Python. The first configure downloads about 44 MB, each file checked by its checksum: SDL3 (built then), HarfBuzz (for the tests), Unicode's data, the Encoding spec's tables, the HTML spec's character references, html5lib's tests, WPT's tree construction tests, fontTools and two test fonts. Linux support is planned.

## After cloning

Switch on the git hooks, which refuse a commit holding personal details (home folders, email addresses):

```
git config core.hooksPath tools/githooks
```

Words of your own to refuse too, such as your username, go one per line in `~/.ocelot-private.txt`, outside the repo ([docs/architecture/personal-check.md](docs/architecture/personal-check.md)).

## Build and run

From the repo root, in a shell with MSYS2's UCRT64 tools on the `PATH`:

```
cmake --preset release
ninja -C build/release run
```

The first command configures once (and fetches what is downloaded); the second builds and starts Ocelot. `cmake --preset debug` and `ninja -C build/debug` make a build for the debugger, and `powershell -File tools/visible_tests.ps1` runs the tests.

## Settings and commands

Settings live in `settings.cfg` in the folder Ocelot starts in: one `key = value` line for each setting changed from its default. Delete a line to bring that default back.

Ocelot is dark by default: `appearance.colorScheme` is `dark` or `light`, and `--send set appearance.colorScheme light` switches it at once. Pages will be told the scheme you prefer; one made only for light stays light, as in Chrome and Firefox.

`ocelot.exe page.html` shows a saved page, laid out again as the window is resized; with no page the window shows its empty canvas. Only HTML's default styles apply until the CSS parser arrives: black text on white, Times New Roman, headings, paragraphs and lists spaced as the spec says.

`--send set window.printInput true` prints every key, text, pointer and wheel event the window gets.

A running Ocelot takes commands from the command line, over a pipe only your Windows user can open (no web page can reach it):

| Command | Does |
|---|---|
| `ocelot.exe` | Starts Ocelot, listening on the pipe `main` |
| `ocelot.exe --pipe <name>` | Starts it on another pipe, so several can run side by side |
| `ocelot.exe --set <key=value>` | Starts it with a setting changed for this run only (any number of times) |
| `ocelot.exe --hidden` | Starts it with its window never shown, for scripts |
| `ocelot.exe --headless <page.html> --dump dom <out.txt>` | Parses a saved page with no window and writes its DOM tree (html5lib's format) to a file |
| `ocelot.exe view-source:<page.html>` | Shows a saved page's text, decoded as the parser read it, in your dark or light scheme |
| Ctrl+U, or `--send view-source` | Switches the window between the page and its text |
| Arrows, PageUp, PageDown, Space, Home, End, the wheel | Scroll the page as Chrome does: a line (40 px), a page (87.5%), the document's ends; the wheel follows Windows' lines a notch (`scroll.wheelNotch`, 100 px at 3 lines); Shift+wheel scrolls sideways |
| `--send scroll down page` | Scrolls the page: `up`, `down`, `left` or `right` by a `line` (40 px, `scroll.lineStep`), a `page` (87.5% of the window, `scroll.pageShare`) or to the `document`'s end |
| `--send scroll-to <x> <y>`, `--send scroll-by <dx> <dy>` | Scrolls the page to a point or by an amount, in px, as far as it goes |
| `ocelot.exe --headless <page.html> --dump layout <out.txt>` | The same, writing its boxes laid out at 800 by 600 (`headless.width`, `headless.height`): a line each, with its place and size |
| `ocelot.exe --headless <page.html> --dump png <out.png>` | The same, writing the page's picture at 800 by 600, as the window would show it |
| `ocelot.exe --fake-clock` | Starts it with time standing still, for tests: `--send advance <ms>` moves it, `--send clock` shows it |
| `ocelot.exe --send help` | Lists the commands of the running Ocelot; add `--pipe <name>` before `--send` for another one |
| `ocelot.exe --send list` | Every setting, its value and what it takes |
| `ocelot.exe --send set <key> <value>` | Changes a setting now; `save-settings` keeps it |
| `ocelot.exe --send screenshot <file.png>` | Saves the window's picture as a PNG, the same whether shown, hidden or covered |
| `ocelot.exe --send quit` | Closes it, as does closing its window |
