# Window

Covers: `src/platform/window`, `src/platform/input`, `src/app/picture`, `src/app/appearance`, `src/app/page_view`, `src/app/screenshot_command`, `src/app/view_source_command`, `src/app/shortcuts`, `src/app/scroll_commands`, `src/app/scroll_settings`, `src/app/wheel_scroll`, `src/platform/wheel_setting`

The browser's window, through SDL3 (`platform/window.h`). Why each choice: `docs/research/WINDOW.md`. The rest of the engine never sees SDL: it gets `WindowEvent`s, and the header names SDL's window type only as a forward declaration.

## Starting

- **Video alone:** `SDL_Init(SDL_INIT_VIDEO)`, never joystick or sensor, which wake the wait every 3 s or every millisecond. The build leaves them out anyway (`docs/architecture/build.md`).
- **The timer resolution left alone:** `SDL_HINT_TIMER_RESOLUTION` is `"0"` before `SDL_Init`, or SDL calls `timeBeginPeriod(1)`, which keeps the CPU from its power-saving states.
- **Resizable,** and with `--hidden` made with `SDL_WINDOW_HIDDEN`: never shown, for Claude's copies (`drive-browser` skill) and the tests. A hidden window still counts for SDL's real wait, which needs a window that is not being destroyed.
- **The size** comes from the start-up settings `window.width` and `window.height` (1024 by 768; 100 to 16384 px), in the screen's own pixels on Windows. One window at a time, made and used on the main thread.
- **`displayScale()`:** the monitor's scale (1.5 at 150%), kept for `devicePixelRatio` once layout reads it.

## Waiting

`waitForEvents(timeout)` sleeps in `SDL_WaitEvent` (`MsgWaitForMultipleObjects` on Windows) until an event, takes every event queued, and returns ours:

| Event | From |
|---|---|
| `closeRequested` | The close button, Alt+F4, the system ending the program (`SDL_EVENT_WINDOW_CLOSE_REQUESTED`, `SDL_EVENT_QUIT`; both come for the last window, kept once), or `requestClose()` |
| `woken` | `wake()` |
| `input` | Keys, text, the pointer or the wheel; `takeInput()` hands them over in order |
| `repaintNeeded` | A new size (`SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED`, which a new window sends too), a new display scale. Windows asking for the pixels is answered by the repaint function instead (below) |

SDL's own events (a new window's size, focus) wake the wait too; it sleeps again until one of ours arrives. The timeout is for tests, so a broken wake fails a test instead of hanging the suite; the main loop waits without one.

**`wake()` from any thread** pushes one SDL user event, registered at start. An atomic flag makes wakes before the next wait one event, so the pipe's thread can never fill SDL's queue. The wait clears the flag before the caller takes its work, so a wake arriving meanwhile sends a new event and nothing is missed.

## Showing pixels

`present(buffer, rects)` copies those rects of a `base::PixelBuffer` into SDL's window surface and shows them with `SDL_UpdateWindowSurfaceRects`: on Windows a GDI bitmap, one `BitBlt` per rect. Rects are clipped to both the buffer and the surface, as the two differ in size until the loop catches up with a resize.

- **A new surface after a resize:** `SDL_GetWindowSurface` makes one at the new size; the old contents are gone, so a resize is shown whole.
- **Rows copied by hand in our format:** the surface is `XRGB8888`, as the buffer is, and each row of a rect is copied with `memcpy`. Not `SDL_ConvertPixels`: given the same format and matching pitches, it copies height times the pitch in one go, as if the rect spanned whole rows, and wrote 640 pixels for a 2 by 2 rect. Another format goes through its blit, which keeps to the rect.
- **`shownPixel(x, y)`** reads what the window got, for tests; screenshots will come from the buffer.

**When Windows asks for the pixels,** the function given to `setRepaint` answers at once. SDL sends `EXPOSED` from `WM_PAINT` (`data1 = 0`: uncovered, or grown during a drag) and every 10 ms while the user drags an edge (`data1 = 1`), when Windows runs its own loop and the wait does not return. An event watch (`SDL_AddEventWatch`) catches both inside the window procedure, on the main thread. Answering only the 10 ms ticks, the first way, left a grown strip unpainted until the next tick: the colour lagged behind the edge. The loop no longer repaints on `EXPOSED`, so nothing is painted twice. An exception from the function cannot cross SDL's C code: it is kept and rethrown by the next wait. The watch sees every event SDL queues, on the queuing thread (the pipe's for a wake), and acts on `EXPOSED` alone. `expose()` sends one, for tests.

## Input (`platform/input.h`)

SDL's input becomes our own events, one `InputEvent` (a `std::variant`) each; `describe` gives one line for each ("key down 0x04 'a' shift"). Positions are the window's pixels.

| Event | Holds |
|---|---|
| `KeyEvent` | Down or up; `physicalKey`, the USB HID usage on page 0x07 (SDL's scancode: 0x04 is A on a US layout, whatever the layout), the source of `KeyboardEvent.code` later; `character`, what the layout puts on the key unshifted (SDL's key code, which applies no modifiers by default), 0 for named keys and for the control characters SDL gives Escape, Enter, Tab, Backspace and Delete; Shift, Control, Alt, Meta (the Windows key); repeat |
| `TextEvent` | Text typed, UTF-8, after the layout, Shift, dead keys and the IME. Text input is on from the start (`SDL_StartTextInput`) |
| `PointerMoveEvent` | Position |
| `PointerButtonEvent` | Down or up; the button in the DOM's order (left, middle, right, back, forward; SDL counts from 1); position; clicks (2 on a double click) |
| `WheelEvent` | Notches (1 per click of a mouse wheel, fractions from a touchpad), y positive away from the user whatever natural scrolling says; the pointer's position |

**`simulate(event)`** turns one of ours back into SDL's and queues it, so it takes the same translation a real one does: for tests, and later for commands that type and click into pages. A simulated text event's string is kept until the wait has read it, as SDL's holds only a pointer.

**`window.printInput`** (live, off by default) prints each event as it arrives. Only shortcuts act on input until pages exist (below); `KeyboardEvent`'s `code` and `key`, wheel pixels, the IME's window and cursors come with DOM events (phase 7) and CSS.

## The picture (`app/picture`)

What the window shows: the page given (`ocelot.exe page.html`), on its canvas in its used scheme: the user's when the page supports it (its `<meta name="color-scheme">`, as view source's has), else light, as a page declaring none renders; without a page, the user's scheme's canvas. `Picture` owns the pixel buffer.

- **`showWhole()`** sizes the buffer to the window, lets the page follow the user's scheme, paints it whole and presents it all: at start, on `repaintNeeded` (a resize too, which lays the page out again at the new size), and as the repaint function.
- **`showChanges()`** paints what changed and presents only its damage: a new colour scheme repaints it whole, when the page follows it (`PageView::followColorScheme`) or there is no page; a page that cannot use it shows nothing new.
- **`scrollTo(position)`** scrolls the page (`PageView::scrollTo`); the picture follows at the next `showChanges`, once for every scroll since (it keeps the position it last painted), as Chromium merges wheel events before a frame. It moves the kept pixels by the distance (`PixelBuffer::shift`) and paints only the strips uncovered, as `ScrollWindowEx`'s update region: rows across the whole width at the edge the page moves from, then columns over the rows left, so no pixel is painted twice. When the strips reach half the window it paints whole instead, Gecko's rule (`docs/research/SCROLLING.md`). Every pixel moved, so it presents the window whole. Cost: one move of the window's pixels a turn of the loop, and the strips' pixels and the runs crossing them, not the page's length.

**The page** (`app/page_view`, until the `page/` layer exists): `PageView` takes the parsed document (`app::readPage`, `app/page_file.h`, shared with `--headless`), finds the schemes it supports once (`css::pageSupportedColorSchemes`), styles it in its used scheme (`css::usedColorScheme` with the user's) and builds its boxes, with the `style` settings as they are at start. `followColorScheme(preferred)` styles and boxes it again, and lays it out at the next paint, only when the used scheme changes: one restyle and layout per switch for such a page, nothing for the rest. `paint(buffer, damage)` lays it out in a viewport the buffer's size and records its display list (`paint.md`) when that size changed since, then rasterizes the damage. Shaping is redone with each layout, as nothing is kept between layouts until dirty layout (`ROADMAP.md`). Its text is in the system's fonts (`app::SystemFontFiles`, tests give Ahem) through its own glyph cache, sized and blended by the `text.*` settings at start. A file that cannot be read is said on standard error and the window shows no page. `show(document, preferred)` replaces the document (none too), its styles and boxes dropped before it as they point into it; `Picture::showPage` calls it with the user's scheme and paints whole, presented by the next `showChanges`.

**Scrolled** (`docs/research/SCROLLING.md`): the page keeps its scroll position, the page point at the buffer's top-left, in whole pixels both ways (a `paint::PageOrigin`, which the raster takes), so moving kept pixels is always exact, as Chromium's integer offsets and Gecko's alignment to device pixels. Each layout finds the viewport's scrolling area (`layout::scrollingArea`, `layout.md`), rounds it to whole pixels as Chromium snaps its scroll size, and keeps `maxScrollPosition()`, the area less the viewport; `scrollTo` clamps between 0 and it (`Window.scroll()`'s steps 7 and 8), and each layout clamps again, as Chromium and Firefox after a resize. Before the first layout only 0 is known, so a position waits for it. A new document starts at the top. Cost: two integer pairs; the area is one walk over the fragments a layout.

**The colour scheme** (`app/appearance.h`, until the `browser/` layer exists): the live setting `appearance.colorScheme`, `dark` (the default) or `light`, the CSS keywords; the window shows `Canvas` and `CanvasText` in it (`css/system_colors.h`, `docs/architecture/css.md`). Pages supporting it are painted in it; they will also see it in `prefers-color-scheme`. One declaring no scheme renders light, the spec's way (`docs/research/COLOR_SCHEME.md`).

## Screenshots (`app/screenshot_command`)

`screenshot <file>` saves the picture as a PNG (`docs/architecture/image.md`): from the buffer, never the screen, so a hidden or covered window gives the same file. It paints what is not yet painted first, as a command earlier in the same batch (a new colour scheme) is shown only after the batch. A relative name is in the folder the browser started in. Refused: no file name or more than one, a minimised window (no pixels), a file that cannot be written. Replies `Saved 400x300 to dark.png`.

## View source and shortcuts (`app/view_source_command`, `app/shortcuts`)

`view-source` toggles the window between the page at its address and its source (`view-source:<file>`; `app::toggledViewSource` gives the other address): the file read again with `readPage` and shown with `Picture::showPage`. A file that cannot be read keeps what is shown and replies why; without a page given there is nothing to toggle. Replies `Showing view-source:page.html`. Cost: one read and parse of the file a run, nothing kept (`docs/research/VIEW_SOURCE.md`).

**Shortcuts** (`shortcutCommand(key)`): a table of a lower-case letter or a key's place (its HID usage), the modifiers held exactly, whether it repeats, and a command line; the loop runs it through the registry and prints a failure on standard error. Ctrl+U runs `view-source`, as Chromium and Firefox: a key down, not a repeat (held down, it runs once, as Chromium), whose character, ignoring ASCII case, and modifiers match. The scrolling keys run `scroll` as Chromium's on Windows (`docs/research/SCROLLING.md`): arrows a line; PageUp, PageDown, Alt+Up and Alt+Down a page; Space a page down, Shift+Space up; Home and End, with or without Ctrl, the document; Shift, Ctrl or Meta otherwise stop them, and Alt+Left and Alt+Right (back and forward) are not scrolling. They are matched by their place, as they print nothing (Space prints the same in every layout), and run again while held. Space will step aside for a focused text field once pages take input. Matched by the letter the layout puts on the key, as Firefox; the window sets SDL's `SDL_HINT_KEYCODE_OPTIONS` to its default, `french_numbers,latin_letters`, so non-Latin layouts' letter keys give the US letters, as both browsers match them. Pages will see keys first and may prevent an unreserved shortcut (phase 7).

## Scrolling (`app/scroll_commands`, `app/scroll_settings`)

Three commands scroll the page shown, as far as it goes, each replying `Scrolled to 0, 175` (where it stopped); keys (above) and the wheel only turn into them:

- **`scroll-to <x> <y>`** puts the page point x, y at the window's top-left.
- **`scroll-by <dx> <dy>`** moves by px, right and down positive.
- **`scroll <up|down|left|right> <line|page|document>`**: a line is `scroll.lineStep` (40 px, Chromium's and WebKit's); a page is `scroll.pageShare` of the window along that axis (0.875, Chromium's on Windows), truncated and at least 1 px as Chromium's page step; a document goes to the end.

Numbers are whole px, typed as integers; past int's range they mean as far as it goes, and sums saturate. Without a page each says so. The settings are live, read at each run.

**The wheel** (`app/wheel_scroll`): each wheel event becomes `scroll-by` its distance, as Chromium on Windows: Windows' lines a notch down (`SPI_GETWHEELSCROLLLINES`, default 3) and characters a notch across (`SPI_GETWHEELSCROLLCHARS`), each `scroll.wheelNotch` / 3 px (100, so Chromium's 100/3 a line); a page a notch down (`pageStep`, shared with `scroll`), at most one an event as Chromium's single page scroll, when Windows says `WHEEL_PAGESCROLL`. Away from the user scrolls up. With Shift held and no tilt the vertical turn scrolls across instead, by the same distance (a page across is a share of the width), towards the user to the right, as Chromium and Firefox on Windows; a tilt with Shift scrolls as it is. `platform::systemWheelSetting` reads the setting at each event, as Chromium does, so a change applies at once; `wheelSettingFrom` turns Windows' numbers into it, capped at 10000, and the fallbacks when a read fails are Chromium's (3 lines, 1 character). Fractions of a px from a touchpad are carried to the next event; a turn that is not a finite number scrolls nothing. The wheel event carries the modifiers held: SDL's has none, so the window reads the keyboard's (`SDL_GetModState`) as it takes the event, and `simulate` sets them (`SDL_SetModState`) as a real wheel's are held; the input printout shows them (`wheel 0 -1 at 5 6 shift`).

## The main loop (`app/main.cpp`)

The window is made first, then the page (read, parsed, styled and boxed) and the picture (laid out and shown whole once), then the command pipe, which wakes the window; the pipe is closed first. Each turn: wait; quit on `closeRequested`, show whole on `repaintNeeded`, print input on `input` if asked and run the shortcuts and wheel turns it holds; run every command line the pipe took; show what the commands changed (a new colour scheme, view source, a scroll). With `commands.enabled` off there is just the window.

**Cost:** asleep while nothing happens: no CPU and no wakes (measured: `docs/BUILDLOG.md`, `window`). RAM: two window-sized pictures, the buffer and the window's bitmap, 4 bytes a pixel each (3.1 MB each at 1024 by 768). Showing a change copies its rects once into the bitmap and once to the screen. A page adds its DOM, styles, boxes, fragments and display list, its glyph cache (at most `text.glyphCacheKilobytes`, 2 MiB) and the faces it uses, mapped (only the pages read cost RAM). A resize lays it out again and paints it whole each frame: O(boxes + text), shaping included, plus the window's pixels.

## Tests

`tests/window_test.cpp`, on hidden windows: the size and not being shown, a new window asking to be painted, a wait timing out, a wake from another thread ending a wait, wakes before a wait being one, `requestClose`, the display scale, `present` copying only its rects and clipping to both sides, a resize asking for a repaint, an expose repainted at once and once only. `tests/input_test.cpp`: each event's line, and each kind sent through SDL by `simulate` and read back, the wheel with the modifiers held and without, control keys without a character, input kept in order and taken once. `tests/picture_test.cpp`: the scheme's canvas shown whole, the buffer following the window's size, a scheme change repainted once, scrolls in one turn moving the picture once, a scroll moving the kept pixels and painting only the strips (rows, columns, both, each way) to the same pixels as the page painted whole there, painting whole from half the window, a scroll shown whole, a page shown light on a dark scheme and kept so when the scheme changes, a page supporting both following a change at `showChanges` and at `showWhole`, a resize laying it out again. `tests/page_view_test.cpp`, in Ahem: no page painting nothing, the page painted (`paintedPixels()` counts what it painted, as `layoutCount()` its layouts), only the damage, laying out only when the size changes, wrapping to the width, a page declaring no scheme light for a dark user, one supporting dark painted dark, a supported switch restyling and laying out once, a switch changing nothing costing nothing, painted from the scroll position, clamped both ways in each axis, kept until the first layout and clamped by each, a new page at its top, none without a page. `tests/scroll_commands_test.cpp`, in Ahem in a hidden window: `scroll-to` moving the window's picture, stopping at the edges, numbers past int64, `scroll-by` from where it is, a line and a page by the settings as they change, a document's ends, across by the window's width, wrong arguments and no page refused. `tests/appearance_test.cpp`: dark by default. `tests/screenshot_command_test.cpp`: the PNG's size and first pixel, a scheme changed but not yet painted, bad uses refused. `tests/view_source_command_test.cpp`: the source shown and the page again, the new document painted for the next `showChanges`, a file gone keeping the page, no page and arguments refused. `tests/shortcuts_test.cpp`: Ctrl+U, matched by the letter not the key's place (Dvorak), either case, exactly its modifiers (not with Shift, AltGr or alone), not on a repeat or a key up; each scrolling key and its modifiers, the modifiers that stop them, scrolling keys repeating, matched by place. `tests/wheel_scroll_test.cpp`: 100 px a notch each way, the system's lines and characters, a page a notch, the setting, fractions carried, a turn not a number ignored, Shift turning it across by the lines or a page of the width, a tilt with Shift and other modifiers left alone, fractions across kept apart, part of a page, Windows' numbers and the system's setting in range. The SDL hint is SDL's default, so no test can see it; Ctrl+U in the running window is checked by eye. The live repaint during a drag is checked by eye.
