---
name: drive-browser
description: Use when you need to look at or control a running Ocelot (its settings, clock, commands), either the user's copy or a hidden copy of your own.
---

# Drive the browser by commands

Commands reach a running Ocelot over a named pipe only the user's Windows account can open: `help`, every setting by its `settings.cfg` key (`set`, `get`, `list`, `reset`, `save-settings`), `clock`, `advance <ms>` (with `--fake-clock`), `screenshot <file>`, `quit`. How they work: `docs/architecture/settings-and-commands.md`, `docs/architecture/clock.md`.

## The user's copy

Only when asked: `build/release/ocelot.exe --send <command...>` (the pipe `main`, or theirs with `--pipe <name>` first). Never quit it, never change its settings unasked.

## A hidden copy of your own

From PowerShell, in one step from start to cleanup. It runs in a folder of its own in the scratchpad, so it never reads the user's `settings.cfg` or writes into the repo:

```powershell
$exe = (Resolve-Path build/release/ocelot.exe).Path
$work = "<scratchpad>\ocelot-run"
New-Item -ItemType Directory -Force $work | Out-Null
Start-Process -FilePath $exe -ArgumentList "--pipe", "claude", "--hidden", "--fake-clock" -WorkingDirectory $work -WindowStyle Hidden
$answered = $false
foreach ($try in 1..50) { & $exe --pipe claude --send clock *> $null; if ($LASTEXITCODE -eq 0) { $answered = $true; break }; Start-Sleep -Milliseconds 100 }
if (-not $answered) { "Ocelot never answered" }
& $exe --pipe claude --send list
& $exe --pipe claude --send advance 16.667
& $exe --pipe claude --send screenshot shot.png
& $exe --pipe claude --send quit
Start-Sleep -Milliseconds 300
Get-CimInstance Win32_Process -Filter "name = 'ocelot.exe'" | Select-Object ProcessId, CommandLine
```

- **IMPORTANT:** the same step ends with `quit` and the process check; `Stop-Process -Id` any of yours left. A leftover copy locks `ocelot.exe` and breaks the user's build. Never end a turn, ask a question or hand over with one running; the Stop hook blocks it (`docs/architecture/hooks.md`).
- **Yours always carry `--pipe claude`,** or `--pipe claude-<something>` to run several side by side; never touch any other. The process check shows each copy's command line.
- **Wait until it answers:** `--send` fails until the pipe is open (a fraction of a second); the loop above retries `clock` for up to 5 s. If it never answers, read the copy's output (`-RedirectStandardError` to a file in `$work`) before starting another.
- **`--fake-clock`** when the result must not depend on time: time stands still until `advance`. Leave it out to see real time.
- **`--hidden` always:** the window is made but never shown, so nothing appears on the user's screen.
- **Launch options:** `--pipe <name>`, `--set key=value` (a setting for this run only, never saved), `--fake-clock`, `--hidden`.
- **A page's DOM needs no copy:** `ocelot.exe --headless <page.html> --dump dom <out.txt>` parses it, writes the tree and exits (`docs/architecture/settings-and-commands.md`).
- **`screenshot <file>`** saves the window's picture as a PNG (relative to `$work`), the same hidden or shown; read the file to look at it. Set the size first with `--set window.width=800` and `--set window.height=600` when it matters.
- Each command prints its reply; a failed one goes to standard error with exit code 1.
