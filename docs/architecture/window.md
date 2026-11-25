# Window

Covers: `src/platform/window`, `src/app/picture`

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
| `repaintNeeded` | A new size (`SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED`, which a new window sends too), the window uncovered (`SDL_EVENT_WINDOW_EXPOSED`), a new display scale |

SDL's own events (a new window's size, focus) wake the wait too; it sleeps again until one of ours arrives. The timeout is for tests, so a broken wake fails a test instead of hanging the suite; the main loop waits without one.

**`wake()` from any thread** pushes one SDL user event, registered at start. An atomic flag makes wakes before the next wait one event, so the pipe's thread can never fill SDL's queue. The wait clears the flag before the caller takes its work, so a wake arriving meanwhile sends a new event and nothing is missed.

## Showing pixels

`present(buffer, rects)` copies those rects of a `base::PixelBuffer` into SDL's window surface and shows them with `SDL_UpdateWindowSurfaceRects`: on Windows a GDI bitmap, one `BitBlt` per rect. Rects are clipped to both the buffer and the surface, as the two differ in size until the loop catches up with a resize.

- **A new surface after a resize:** `SDL_GetWindowSurface` makes one at the new size; the old contents are gone, so a resize is shown whole.
- **Rows copied by hand in our format:** the surface is `XRGB8888`, as the buffer is, and each row of a rect is copied with `memcpy`. Not `SDL_ConvertPixels`: given the same format and matching pitches, it copies height times the pitch in one go, as if the rect spanned whole rows, and wrote 640 pixels for a 2 by 2 rect. Another format goes through its blit, which keeps to the rect.
- **`shownPixel(x, y)`** reads what the window got, for tests; screenshots will come from the buffer.

**While the user drags an edge,** Windows runs its own loop and the wait does not return. SDL then sends `EXPOSED` with `data1 = 1` every 10 ms; an event watch (`SDL_AddEventWatch`) catches it inside that loop, on the main thread, and calls the function given to `setLiveRepaint`. An exception from it cannot cross SDL's C code: it is kept and rethrown by the next wait. The watch sees every event SDL queues, on the queuing thread (the pipe's for a wake), and acts on that one alone.

## The picture (`app/picture`)

What the window shows: the background alone until pages paint (phase 3). `Picture` owns the pixel buffer.

- **`showWhole()`** sizes the buffer to the window, paints the background and presents it all: at start, on `repaintNeeded`, and during a drag.
- **`showChanges()`** paints what changed and presents only its damage; so far that is the background, the live settings `window.background.red`, `.green` and `.blue` (0 to 255, white by default, the canvas colour CSS gives a page without one).

## The main loop (`app/main.cpp`)

The window is made first, then the picture (shown whole once), then the command pipe, which wakes the window; the pipe is closed first. Each turn: wait; quit on `closeRequested`, show whole on `repaintNeeded`; run every command line the pipe took; show what the commands changed. With `commands.enabled` off there is just the window.

**Cost:** asleep while nothing happens. A hidden copy at 1024 by 768, measured idle (release): 0.03 s of CPU in all after start-up, 9.3 MB private memory, of which the buffer and the window's bitmap are 3.1 MB each. Showing a change copies its rects once into the bitmap and once to the screen. Wakes per second come with substep 7.

## Tests

`tests/window_test.cpp`, on hidden windows: the size and not being shown, a new window asking to be painted, a wait timing out, a wake from another thread ending a wait, wakes before a wait being one, `requestClose`, the display scale, `present` copying only its rects and clipping to both sides, a resize asking for a repaint. `tests/picture_test.cpp`: the background shown whole, the buffer following the window's size, a background change repainted once. The live repaint during a drag is checked by eye.
