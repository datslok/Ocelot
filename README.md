# Ocelot

Ocelot is a web browser written from scratch in C++23: its own HTML, CSS, layout, painting, networking and JavaScript engine. Fast and capable, with a built-in ad blocker and plugins written in JavaScript.

- [ROADMAP.md](ROADMAP.md): what is built and what comes next
- [docs/research/BROWSER_PLAN.md](docs/research/BROWSER_PLAN.md): how it is designed and why
- [docs/INDEX.md](docs/INDEX.md): every doc

Status: phase 0, foundations. `ocelot.exe` opens a dark window and takes commands until it is closed or told to quit.

## Requirements

Windows with **MSYS2** (UCRT64): GCC with C++23, CMake, Ninja, Python. SDL3 is downloaded and built on the first configure. Linux support is planned.

## After cloning

Switch on the git hooks, which refuse a commit holding personal details (home folders, email addresses):

```
git config core.hooksPath tools/githooks
```

Words of your own to refuse too, such as your username, go one per line in `~/.ocelot-private.txt`, outside the repo ([docs/architecture/personal-check.md](docs/architecture/personal-check.md)).

## Settings and commands

`--send set window.printInput true` prints every key, text, pointer and wheel event the window gets.

Ocelot is dark by default: `appearance.colorScheme` is `dark` or `light`, and `--send set appearance.colorScheme light` switches it at once. Pages will be told the scheme you prefer; one made only for light stays light, as in Chrome and Firefox.

Settings live in `settings.cfg` in the folder Ocelot starts in: one `key = value` line for each setting changed from its default. Delete a line to bring that default back.

A running Ocelot takes commands from the command line, over a pipe only your Windows user can open (no web page can reach it):

| Command | Does |
|---|---|
| `ocelot.exe` | Starts Ocelot, listening on the pipe `main` |
| `ocelot.exe --pipe <name>` | Starts it on another pipe, so several can run side by side |
| `ocelot.exe --set <key=value>` | Starts it with a setting changed for this run only (any number of times) |
| `ocelot.exe --hidden` | Starts it with its window never shown, for scripts |
| `ocelot.exe --fake-clock` | Starts it with time standing still, for tests: `--send advance <ms>` moves it, `--send clock` shows it |
| `ocelot.exe --send help` | Lists the commands of the running Ocelot; add `--pipe <name>` before `--send` for another one |
| `ocelot.exe --send list` | Every setting, its value and what it takes |
| `ocelot.exe --send set <key> <value>` | Changes a setting now; `save-settings` keeps it |
| `ocelot.exe --send screenshot <file.png>` | Saves the window's picture as a PNG, the same whether shown, hidden or covered |
| `ocelot.exe --send quit` | Closes it, as does closing its window |
