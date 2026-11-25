# Window

Covers: `src/platform/window`

The browser's window, through SDL3 (`platform/window.h`). Why each choice: `docs/research/WINDOW.md`. The rest of the engine never sees SDL: it gets `WindowEvent`s, and the header names SDL's window type only as a forward declaration.

## Starting

- **Video alone:** `SDL_Init(SDL_INIT_VIDEO)`, never joystick or sensor, which wake the wait every 3 s or every millisecond. The build leaves them out anyway (`docs/architecture/build.md`).
- **The timer resolution left alone:** `SDL_HINT_TIMER_RESOLUTION` is `"0"` before `SDL_Init`, or SDL calls `timeBeginPeriod(1)`, which keeps the CPU from its power-saving states.
- **Resizable,** and with `--hidden` made with `SDL_WINDOW_HIDDEN`: never shown, for Claude's copies (`drive-browser` skill) and the tests. A hidden window still counts for SDL's real wait, which needs a window that is not being destroyed.
- **The size** comes from the start-up settings `window.width` and `window.height` (1024 by 768; 100 to 16384 px). One window at a time, made and used on the main thread.

## Waiting

`waitForEvents(timeout)` sleeps in `SDL_WaitEvent` (`MsgWaitForMultipleObjects` on Windows) until an event, takes every event queued, and returns ours:

| Event | From |
|---|---|
| `closeRequested` | The close button, Alt+F4, the system ending the program (`SDL_EVENT_WINDOW_CLOSE_REQUESTED`, `SDL_EVENT_QUIT`; both come for the last window, kept once), or `requestClose()` |
| `woken` | `wake()` |

SDL's own events (a new window's size, focus) wake the wait too; it sleeps again until one of ours arrives. The timeout is for tests, so a broken wake fails a test instead of hanging the suite; the main loop waits without one.

**`wake()` from any thread** pushes one SDL user event, registered at start. An atomic flag makes wakes before the next wait one event, so the pipe's thread can never fill SDL's queue. The wait clears the flag before the caller takes its work, so a wake arriving meanwhile sends a new event and nothing is missed.

## The main loop (`app/main.cpp`)

The window is made first, then the command pipe, which wakes it; the pipe is closed first. Each turn: wait, quit on `closeRequested`, then run every command line the pipe took. With `commands.enabled` off there is just the window.

**Cost:** asleep while nothing happens. A hidden copy, measured idle (release): 0.08 s of CPU in all after start-up, 3.3 MB private memory. Wakes per second come with substep 7.

## Tests

`tests/window_test.cpp`, on hidden windows: the size and not being shown, a wait timing out with nothing to do, a wake from another thread ending a wait, wakes before a wait being one, `requestClose`.
