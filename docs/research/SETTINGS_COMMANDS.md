# Settings and commands

How shipped browsers store settings and let a running browser be driven from outside, with sources and numbers, and what Ocelot takes. The starting point is GameEngine's settings and commands (its `docs/architecture/settings-and-commands.md`), which this weighs against the browsers. Marked **[inf]**: a reading of the cited code, not something it states.

## Settings

### What shipped browsers do

| | Declared | Stored | Written when | Unknown or bad keys |
|---|---|---|---|---|
| Chromium | Registered at run time with name, type and default; an unregistered pref does not exist ([pref_service.cc](https://chromium.googlesource.com/chromium/src/+/main/components/prefs/pref_service.cc)) | JSON in the profile; only the user's values, defaults in a store of their own [inf] ([json_pref_store.cc](https://chromium.googlesource.com/chromium/src/+/main/components/prefs/json_pref_store.cc)) | Batched over 10 s (`kDefaultCommitInterval`), to a temp file then swapped in; on Windows the swap is retried 5 times 100 ms apart, as antivirus holds files ([important_file_writer.cc](https://chromium.googlesource.com/chromium/src/+/main/base/files/important_file_writer.cc)) | Unknown keys kept; a value of the wrong type dropped; an unreadable file moved aside to `.bad` |
| Firefox | `StaticPrefList.yaml`: name, type, default, `mirror` (`always`, `once` = read at start-up, `never`); generates `StaticPrefs::foo_bar()` getters ([libpref docs](https://firefox-source-docs.mozilla.org/modules/libpref/index.html)) | `prefs.js`: only values changed from the default; setting the default removes the line | 500 ms after a change, off the main thread; the whole file rewritten | Not confirmed |
| Ladybird | `WebView::Settings`, one class of typed fields ([Settings.cpp](https://raw.githubusercontent.com/LadybirdBrowser/ladybird/master/Libraries/LibWebView/Settings.cpp)) | `Settings.json` in the profile's config folder | At once, on every change, synchronously | Each field checked alone, a bad one falls back to its default; unknown keys dropped on the next save [inf] |
| Servo | One typed `Preferences` struct; `pref!(name)` with a wrong name is a compile error ([prefs.rs](https://github.com/servo/servo/blob/main/components/config/prefs.rs)) | `prefs.json`, then each `--prefs-file`, later ones winning; `--pref` for one ([servoshell prefs](https://doc.servo.org/src/servoshell/prefs.rs.html)) | | Not confirmed |

**Layers:** Chromium reads, highest first: policy, supervised user, extension, command line, user, recommended policy, default ([pref_value_store.h](https://chromium.googlesource.com/chromium/src/+/main/components/prefs/pref_value_store.h)). Every browser here puts the command line above the saved file.

### What Ocelot takes

- **GameEngine's visitor, kept:** each settings struct names its fields once in `visit()`, typed and with limits; the file, the commands and the defaults' tests walk it. It is Servo's typed struct and Firefox's one declaration per pref, without a generator: a wrong name is a compile error, and nothing is looked up by string at run time except from the file and commands. Start-up-only fields are Firefox's `mirror: once`.
- **Only changed values saved,** as Firefox, Chromium and GameEngine do: an improved default reaches everyone who never touched it.
- **Unknown keys kept,** as Chromium does, unlike Ladybird: a line a newer build wrote survives an older build's save, with a warning. GameEngine keeps other games' sections the same way.
- **Saved atomically,** as Chromium does: a temp file in the same folder, then a rename over the old, so a crash leaves the old file or the new, never half. The antivirus retry waits until a save fails in practice.
- **Saved on request for now** (`save-settings`): no settings UI exists yet. When one arrives, Firefox's 500 ms after the last change, since a browser can be killed any time; Chromium's 10 s loses more.
- **Layers:** defaults, then `settings.cfg`, then `--set`, as GameEngine and every browser here. Policy and extension layers wait for plugins (phase 8).

## Commands

### Inside the browser

Chromium names each command by an integer (`IDC_NEW_TAB`), keeps whether it is enabled and who watches it (`CommandUpdaterImpl`, [command_updater_impl.h](https://chromium.googlesource.com/chromium/src/+/main/chrome/browser/command_updater_impl.h)), and maps keys to commands in one table (`{VKEY_T, EF_CONTROL_DOWN, IDC_NEW_TAB}`, [accelerator_table.h](https://chromium.googlesource.com/git/chromium/+/trunk/chrome/browser/ui/views/accelerator_table.h)).

**Ocelot:** GameEngine's `CommandRegistry` by name (`set`, `get`, `help`), as text lines in and text replies out, so scripts, tests and an agent use what a key would. A key table mapping keys to command lines, and an enabled state per command, come with the browser UI, when Back can be greyed out.

### From outside

| Browser | How | Who can reach it |
|---|---|---|
| Chrome, DevTools | `--remote-debugging-port`: HTTP and WebSocket on localhost. A `Host` that is not an IP or localhost is refused (defeats DNS rebinding [inf]); since Chrome 111 a WebSocket with an `Origin` not in `--remote-allow-origins` is refused ([devtools_http_handler.cc](https://chromium.googlesource.com/chromium/src/+/main/content/browser/devtools/devtools_http_handler.cc)) | Any local process, with no password |
| Chrome, pipe | `--remote-debugging-pipe`: file handles 3 and 4 the launcher passes, messages ended by NUL, 100 MB cap ([devtools_pipe_handler.cc](https://chromium.googlesource.com/chromium/src/+/main/content/browser/devtools/devtools_pipe_handler.cc)) | Only the launching process [inf] |
| Chrome 136 | Both ignored on the default profile: "attackers using Chrome Remote Debugging to extract cookies" ([Chrome blog, March 2025](https://developer.chrome.com/blog/remote-debugging-port)) | |
| Firefox | Remote Agent on localhost:9222, loopback only, by default refusing any request with an `Origin` ([remote security](https://firefox-source-docs.mozilla.org/remote/Security.html)); Marionette on 2828; geckodriver refuses any `Origin` "to protect against malicious websites" ([geckodriver flags](https://firefox-source-docs.mozilla.org/testing/geckodriver/Flags.html)) | Any local process |
| Ladybird | WebDriver as its own process on 127.0.0.1:8000, "no authentication"; it talks to the browser over a socket in the runtime folder ([WebDriver main.cpp](https://raw.githubusercontent.com/LadybirdBrowser/ladybird/master/Services/WebDriver/main.cpp)) | Any local process |
| Chrome, second launch | A second `chrome.exe` hands its command line to the running one: on Windows a hidden window found by the profile path, `WM_COPYDATA` with `START\0<cwd>\0<command line>` ([process_singleton_win.cc](https://chromium.googlesource.com/chromium/src/+/main/chrome/browser/process_singleton_win.cc)); on Linux a Unix socket, a random cookie checked as `/tmp` is shared, 32 KiB at most ([process_singleton_posix.cc](https://chromium.googlesource.com/chromium/src/+/main/chrome/browser/process_singleton_posix.cc)) | The same user |

**Web pages reach localhost ports.** Any page in any browser on the machine can send requests to `127.0.0.1`. Chrome asks the user first only since Chrome 142 (Local Network Access, which replaced Private Network Access's preflights, [Chrome blog](https://developer.chrome.com/blog/local-network-access)); other browsers do not. This is why Chrome and Firefox check `Host` and `Origin` on theirs.

**GameEngine's socket is a TCP port on 127.0.0.1 with a line protocol.** In a browser it is reachable by every web page: a `fetch` to it sends `GET / HTTP/1.1` as its first line, which is safe today only because no command is named `GET`; and commands such as `screenshot <file>` write files. Rule 9 (the engine never trusts a page) rules out depending on that luck.

**Named pipes are not reachable from the web** [inf]: no web API opens one; pages reach only http(s), ws(s) and WebRTC. Windows restricts them further ([pipe security](https://learn.microsoft.com/en-us/windows/win32/ipc/named-pipe-security-and-access-rights), [CreateNamedPipe](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-createnamedpipea)):

- A pipe with the default security lets Everyone read, so Ocelot's gets an explicit DACL: the current user only.
- `PIPE_REJECT_REMOTE_CLIENTS` refuses other machines.
- `FILE_FLAG_FIRST_PIPE_INSTANCE` fails if the name is already taken, so no other process can squat it first.

### What Ocelot takes

- **A named pipe, not a port:** `\\.\pipe\ocelot-<name>`, current user only, remote clients refused, first instance only. On Linux (phase 15), a Unix socket in the user's runtime folder, mode 0700, as Ladybird's WebDriver and Chromium's second launch do.
- **The pipe's name replaces the port:** `--pipe <name>` (default `main`, as `ocelot-ocelot` reads badly); Claude's copies use `--pipe claude`, which the Stop hook and the `drive-browser` skill look for instead of `--port 47620`.
- **GameEngine's protocol kept:** one command per connection, a line in (64 KB at most), the reply until the pipe closes, `OK` or `ERROR` then text.
- **Waiting costs nothing:** GameEngine polls its socket each frame, but Ocelot sleeps when idle. A thread blocks on the pipe (no CPU while waiting, one small stack), queues each line and wakes the main loop; commands run on the main thread between events, so they stay deterministic.
- **Later, a second launch** (`ocelot.exe https://...` while one runs) sends `open <url>` over the same pipe, as Chrome's second launch does; it needs tabs (phase 4).
- **Cost:** settings are read once at start-up and written only on `save-settings`; the pipe is one thread asleep. Nothing grows with page or list size.
