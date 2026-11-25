# The window: waiting, presenting pixels, input

How SDL3 (3.4) and shipped browsers wait for events without using the CPU, put a CPU-drawn picture on screen, handle high DPI and read keys, mouse and wheel; how SDL3 gets into the build; and what Ocelot takes. SDL sources are at the `release-3.4.0` tag unless named otherwise (`GH` = `https://github.com/libsdl-org/SDL/blob/release-3.4.0/`). Marked **[inf]**: a reading of the cited code, not something it states.

## Waiting with no CPU

### How SDL3 waits on Windows

- **A true sleep:** `WIN_WaitEventTimeout` calls `MsgWaitForMultipleObjects(0, NULL, FALSE, timeout, QS_ALLINPUT)`, `INFINITE` without a timeout: the kernel wakes it, no polling ([SDL_windowsevents.c#L2499-L2546](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/video/windows/SDL_windowsevents.c#L2499-L2546)).
- **Hidden wake-ups** shorten that wait (`SDL_events_get_polling_interval`, [SDL_events.c#L57-L66, L1554-L1590](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/events/SDL_events.c#L57-L66)):

| When | Wakes |
|---|---|
| Joystick subsystem on, auto-update on, no stick open | every 3 s |
| Any joystick or sensor open | every 1 ms |
| Linux built with D-Bus; a tray icon | every 3 s; every 50 ms |
| Video only, a window open | never |

- **Trap: no window, no real wait.** The device wait runs only when a window exists; without one `SDL_WaitEvent` loops on `SDL_DelayNS(1 ms)`, about 1000 wakes a second ([SDL_events.c#L1752-L1786](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/events/SDL_events.c#L1752-L1786)).
- **Trap: SDL raises the timer resolution.** `SDL_InitTicks` calls `timeBeginPeriod(1)` unless `SDL_HINT_TIMER_RESOLUTION` is `"0"` before `SDL_Init` ([SDL_timer.c#L549-L595](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/timer/SDL_timer.c#L549-L595)). Microsoft: a higher resolution "can also prevent the CPU power management system from entering power-saving modes"; since Windows 10 2004 it affects the calling process only ([timeBeginPeriod](https://learn.microsoft.com/en-us/windows/win32/api/timeapi/nf-timeapi-timebeginperiod)). In 2014 Chrome's global 1 ms resolution woke the CPU 1000 times a second instead of 64 ([The Register](https://www.theregister.com/2014/07/19/chrome_power_sucking_bug/)).
- **Waking from another thread:** `SDL_PushEvent` from any thread queues the event and calls `SDL_SendWakeupEvent`, which swaps `wakeup_window` to null atomically (at most one wake per wait) and posts `_SDL_WAKEUP` to the window, ending the wait at once ([SDL_events.c#L1129-L1146](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/events/SDL_events.c#L1129-L1146), [SDL_windowsevents.c#L2548-L2552](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/video/windows/SDL_windowsevents.c#L2548-L2552)). A registered user event (`SDL_RegisterEvents`) is the intended way; one `PostMessage` per wake [inf].

### How browsers wake their UI thread

- **Chromium** (`MessagePumpForUI`, [message_pump_win.cc](https://chromium.googlesource.com/chromium/src/+/main/base/message_loop/message_pump_win.cc)): waits in `MsgWaitForMultipleObjectsEx(1, &event_, delay, QS_ALLINPUT, MWMO_INPUTAVAILABLE)`; other threads signal the event; delayed work uses the wait's timeout, because native timers "have a poor, 10ms, granularity". It raises the timer resolution only while high-resolution timers are asked for (1 ms on AC, 8 ms on battery), else the default "typically 15.625" ms ([time_win.cc](https://chromium.googlesource.com/chromium/src/+/main/base/time/time_win.cc)).
- **Firefox** (`nsAppShell`, [nsAppShell.cpp](https://searchfox.org/mozilla-central/source/widget/windows/nsAppShell.cpp)): other threads post a registered message to a hidden window; it sleeps in `MsgWaitForMultipleObjectsEx` ([WinUtils.cpp](https://searchfox.org/mozilla-central/source/widget/windows/WinUtils.cpp)).
- **Ladybird** (its own loop on Windows, [EventLoopImplementationWindows.cpp](https://github.com/LadybirdBrowser/ladybird/blob/master/Libraries/LibCore/EventLoopImplementationWindows.cpp)): one I/O completion port; events, sockets and a high-resolution waitable timer tied to it, so no `timeBeginPeriod`; `wake()` is `SetEvent`.
- **Measuring:** no published idle numbers for SDL3 apps or browsers today. Chromium's `IdleWakeups` tool counts any process's wakes per second ([tools/win/IdleWakeups](https://chromium.googlesource.com/chromium/src/+/master/tools/win/IdleWakeups/)); its energy guide calls them "a proxy for energy consumption".

### Resizing: Windows' own loop

While the user drags an edge, `DefWindowProc` runs a loop of its own and `SDL_WaitEvent` does not return.

- **SDL:** on `WM_ENTERSIZEMOVE` it starts a `SetTimer` of `USER_TIMER_MINIMUM` (10 ms), killed on `WM_EXITSIZEMOVE` ([SDL_windowsevents.c#L1869-L1922](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/video/windows/SDL_windowsevents.c#L1869-L1922)); each tick sends `SDL_EVENT_WINDOW_EXPOSED` with `data1 = 1` (live resize) ([SDL_video.c#L4302-L4312](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/video/SDL_video.c#L4302-L4312)). So 100 Hz during a drag and only then. With our own loop, the redraw happens in an event watch (`SDL_AddEventWatch`), run on the main thread from inside the window procedure [inf].
- **Chromium** lets its tasks run inside the drag's nested loop ("Since redraws occur in drag-induced nested message loops"), and returns 1 from `WM_ERASEBKGND` "to prevent resize flicker" ([hwnd_message_handler.cc](https://chromium.googlesource.com/chromium/src/+/main/ui/views/win/hwnd_message_handler.cc)).
- **Firefox** treats the first `WM_SIZING` after `WM_ENTERSIZEMOVE` as the start of a live resize and presents once more when it ends ([nsWindow.cpp](https://searchfox.org/mozilla-central/source/widget/windows/nsWindow.cpp)).

## Putting CPU pixels on screen

### SDL3's two ways

| | Window surface (`SDL_GetWindowSurface`, `SDL_UpdateWindowSurfaceRects`) | Renderer and streaming texture (`SDL_UpdateTexture`, `SDL_RenderPresent`) |
|---|---|---|
| On Windows | A GDI DIB section, one `BitBlt` per damaged rect ([SDL_windowsframebuffer.c](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/video/windows/SDL_windowsframebuffer.c)) | Direct3D 11 first; a 2-buffer flip swap chain ([SDL_render_d3d11.c#L885-L896](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/render/direct3d11/SDL_render_d3d11.c#L885-L896)) |
| Per update | Copies only the rects given | Uploads the changed area, then redraws and presents the whole window: "The backbuffer should be considered invalidated after each present" ([SDL_render.h#L2579](https://github.com/libsdl-org/SDL/blob/release-3.4.0/include/SDL3/SDL_render.h#L2579)); no dirty rects passed to `Present` |
| RAM at 1920×1080 | The DIB, 8.3 MB | The texture 8.3 MB, two swap-chain buffers 16.6 MB, the D3D and driver DLLs [inf]; no published measure of a D3D11 device's cost |
| Vsync | None: frames paced by our clock [inf] | Yes |
| SDL's default | Yes for the `windows` driver: "GDI BitBlt() is way faster than Direct3D dynamic textures right now" ([SDL_video.c#L3579-L3617](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/video/SDL_video.c#L3579-L3617)) | Forced by `SDL_HINT_FRAMEBUFFER_ACCELERATION` |

- **Format:** read from the screen, falling back to `XRGB8888` (32 bits, top-down rows, pitch rounded to 4 bytes); read `surface->format`, never assume it.
- **Resize:** a new pixel size invalidates the surface; `SDL_UpdateWindowSurfaceRects` then fails until `SDL_GetWindowSurface` makes a new one, contents lost, so the whole window is repainted ([SDL_video.c#L3683-L3746, L4297](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/video/SDL_video.c#L3683-L3746)).
- **DWM** keeps a redirection surface for a GDI-drawn window, probably a second window-sized copy ([extended styles](https://learn.microsoft.com/en-us/windows/win32/winmsg/extended-window-styles)) [inf].

### What browsers do with software-drawn pixels

- **Chromium** software compositing on Windows: draws into shared memory and copies only `damage_rect` to the window's DC with a GDI blit; layered windows use `UpdateLayeredWindow` on the whole window ([software_output_device_win.cc](https://chromium.googlesource.com/chromium/src/+/refs/heads/main/components/viz/service/display_embedder/software_output_device_win.cc)). One backing for all windows, sized to the largest, 4 bytes a pixel, capped at 512 MiB ([output_device_backing.cc](https://chromium.googlesource.com/chromium/src/+/refs/heads/main/components/viz/service/display_embedder/output_device_backing.cc)). A DXGI swap-chain path exists behind a flag, off by default.
- **Firefox** software WebRender: first tiles uploaded to a D3D11 compositor; the fallback draws only `mDirtyRegion` onto the window's DC through GDI ([RenderCompositorSWGL.cpp](https://searchfox.org/mozilla-central/source/gfx/webrender_bindings/RenderCompositorSWGL.cpp)).
- **Ladybird** (Qt): the page's process sends a shared bitmap with a damage rect, but the widget path draws the whole bitmap, ignoring it (`(void)damage_rect`, [WebContentView.cpp](https://github.com/LadybirdBrowser/ladybird/blob/master/UI/Qt/WebContentView.cpp)).
- **Servo** is GL-first; its software context is a software OpenGL, "bad performance but consistent output" ([rendering_context](https://doc.servo.org/paint_api/rendering_context/index.html)).

### Damage: how many rects

- **Chromium** copies one rect a frame, the damage's bounding box (`damage_rect` in [software_output_device_win.cc](https://chromium.googlesource.com/chromium/src/+/refs/heads/main/components/viz/service/display_embedder/software_output_device_win.cc)).
- **Firefox** keeps a region of rects and simplifies it to a few when it grows, merging into bounding boxes (`nsRegion::SimplifyOutward(maxRects)`, [nsRegion.h](https://searchfox.org/mozilla-central/source/gfx/src/nsRegion.h)).
- **Ocelot:** up to 8 rects, those overlapping or touching merged, all into one past 8: two small far-apart changes stay two small copies, and merging stays cheap.

### Linux later

X11's window surface uses MIT-SHM, one `XShmPutImage` per rect ([SDL_x11framebuffer.c](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/video/x11/SDL_x11framebuffer.c)). Wayland has no native window surface in SDL, so it goes through the renderer and presents the whole window [inf]; damage-only there would need our own `wl_shm` path in `platform/` (phase 15).

## High DPI

- **SDL3 on Windows** sets per-monitor v2 awareness by default (hint `SDL_WINDOWS_DPI_AWARENESS`, [SDL_windowsvideo.c#L505-L583](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/video/windows/SDL_windowsvideo.c#L505-L583)). Windows works in physical pixels: window size equals pixel size, pixel density 1.0, `SDL_GetWindowDisplayScale` gives the scale (2.0 at 200%); `SDL_WINDOW_HIGH_PIXEL_DENSITY` changes nothing there. macOS and Wayland use points with a density above 1 ([README-highdpi.md](https://github.com/libsdl-org/SDL/blob/release-3.4.0/docs/README-highdpi.md)).
- **Events:** `SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED` on creation and each resize; `SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED` when the scale differs ([SDL_video.c#L1863-L1900](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/video/SDL_video.c#L1863)).
- **Another monitor:** SDL handles `WM_GETDPISCALEDSIZE` and `WM_DPICHANGED` ([SDL_windowsevents.c#L2339-L2460](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/video/windows/SDL_windowsevents.c#L2339-L2460)); Microsoft says to take the suggested rect, or "your window will appear to be half as large" ([WM_DPICHANGED](https://learn.microsoft.com/en-us/windows/win32/hidpi/wm-dpichanged)). Chromium uses scale = DPI / 96 and ignores the first `WM_DPICHANGED` at start-up ([hwnd_message_handler.cc](https://chromium.googlesource.com/chromium/src/+/refs/heads/main/ui/views/win/hwnd_message_handler.cc)). What SDL's two handlers do together is to be checked by dragging a window between monitors.
- **devicePixelRatio** is a CSS pixel's size at the current zoom over a device pixel's ([CSSOM View](https://drafts.csswg.org/cssom-view/#dom-window-devicepixelratio)): for us, display scale × page zoom. A change means new layout, a new surface and a full repaint [inf].

## Input

- **Keys:** SDL scancodes are USB HID usages, page 0x07 (A = 4, `SDL_SCANCODE_COUNT` 512, [SDL_scancode.h](https://github.com/libsdl-org/SDL/blob/main/include/SDL3/SDL_scancode.h)); `KeyboardEvent.code` names the physical key from the same HID tables ([UI Events code](https://www.w3.org/TR/uievents-code/)). Chromium's `dom_code_data.inc` holds the USB usage and the code string on each of about 245 rows (`0x070004 "KeyA"`, [dom_code_data.inc](https://chromium.googlesource.com/chromium/src/+/main/ui/events/keycodes/dom/dom_code_data.inc)), so a scancode becomes `code` by one table lookup [inf]. Ladybird derives `code` from a layout-dependent key code, so it is not truly physical [inf] ([KeyboardEvent.cpp](https://github.com/LadybirdBrowser/ladybird/blob/master/Libraries/LibWeb/UIEvents/KeyboardEvent.cpp)).
- **`key`** is the printed character or a named value (`Dead`, `Process` for the IME, [UI Events key](https://www.w3.org/TR/uievents-key/)), decided at keydown, before SDL's text event: so from `SDL_GetKeyFromScancode` and the modifiers [inf].
- **Text and IME:** `SDL_StartTextInput(window)`, per window; `SDL_EVENT_TEXT_INPUT` in UTF-8; composition through `SDL_EVENT_TEXT_EDITING`, the IME window placed with `SDL_SetTextInputArea`. On Windows SDL uses IMM32, not TSF ([SDL_windowskeyboard.c](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/video/windows/SDL_windowskeyboard.c)).
- **Mouse:** float positions relative to the window, physical pixels on Windows ([SDL_MouseMotionEvent](https://wiki.libsdl.org/SDL3/SDL_MouseMotionEvent)).
- **Wheel:** SDL gives float notches (`delta / WHEEL_DELTA`, 120 a notch, so a precise touchpad sends fractions, [WM_MOUSEWHEEL](https://learn.microsoft.com/en-us/windows/win32/inputdev/wm-mousewheel)). Chromium: notches × `SPI_GETWHEELSCROLLLINES` (default 3) × 100/3 px, so **100 px a notch**; `deltaMode` is pixels, pages only for page scrolling ([web_input_event_builders_win.cc](https://chromium.googlesource.com/chromium/src/+/main/ui/events/blink/web_input_event_builders_win.cc), [wheel_event.cc](https://chromium.googlesource.com/chromium/src/+/main/third_party/blink/renderer/core/events/wheel_event.cc)). Ladybird: 40 px a line ([WebContentView.cpp](https://github.com/LadybirdBrowser/ladybird/blob/master/UI/Qt/WebContentView.cpp)).
- **Cursors:** SDL 3.4 has 20 system cursors (default, text, wait, pointer, resizes, ...); SDL's unreleased `main` adds 14 more, which with `SDL_HideCursor` covers every CSS cursor keyword [inf] ([SDL_mouse.h](https://github.com/libsdl-org/SDL/blob/main/include/SDL3/SDL_mouse.h)).

## Getting SDL3

The latest release is 3.4.20 (3 Nov 2026), a patch release about monthly; licence zlib ([releases](https://github.com/libsdl-org/SDL/releases)). Built here (MSYS2 GCC, Ninja, 16 threads):

| | Configure | Build | Stripped `SDL3.dll` |
|---|---|---|---|
| Every subsystem | about 58 s | 15.7 s, 267 files | 4.00 MB |
| Video and OpenGL only | | 12.2 s, 224 files | 2.45 MB |

| | MSYS2 package (3.4.18 installed) | A pinned release built from source |
|---|---|---|
| Version | Changes with each `pacman -Syu`; Linux distributions differ (Debian 3.2.20) | The same everywhere |
| Size | 4.03 MB, everything in | Unused subsystems off, linked statically: no DLL |
| Cost | Nothing | About a minute on a fresh configure |
| Upkeep | Automatic | A version and checksum bumped by hand |

SDL supports vendoring with `add_subdirectory(... EXCLUDE_FROM_ALL)`; subsystems switch off at build time (`SDL_AUDIO`, `SDL_GPU`, `SDL_JOYSTICK`, `SDL_HAPTIC`, `SDL_HIDAPI`, `SDL_SENSOR`, `SDL_CAMERA`, `SDL_POWER`, `SDL_DIALOG`, `SDL_TRAY`, [CMakeLists.txt](https://github.com/libsdl-org/SDL/blob/release-3.4.20/CMakeLists.txt), [README-cmake](https://wiki.libsdl.org/SDL3/README-cmake)). Godot vendors 3.4.20 with unused subsystems removed by a script ([thirdparty/README.md](https://github.com/godotengine/godot/blob/master/thirdparty/README.md)).

## What Ocelot takes

- **SDL 3.4.20 pinned:** `tools/fetch_sdl.py` downloads the release, checks its SHA-256 and unpacks it into the build folder; CMake only lists it. Linked statically, video and render only (render kept for Wayland's window surface later); audio, GPU, joystick, haptic, HIDAPI, sensor, camera, power, dialog and tray off.
- **Waiting:** `SDL_INIT_VIDEO` only, `SDL_HINT_TIMER_RESOLUTION` `"0"`, the window made before the first wait. The pipe thread (later network threads) wakes the main thread by pushing one registered user event. Idle: no wakes at all.
- **Presenting: the window surface,** Chromium's and SDL's choice on Windows. The engine draws into its own pixel buffer (32-bit, one fixed format), never SDL's, so a hidden window, a headless run and a screenshot give the same pixels (rule 7); `platform/` copies only the damaged rects into the window surface and blits them. A resize gets a new surface and repaints whole; a live drag repaints from an event watch on `EXPOSED` with `data1 = 1`.
- **High DPI:** per-monitor v2 (SDL's default); sizes in physical pixels; the display scale kept for later (`devicePixelRatio`); a scale change repaints whole.
- **Input:** `platform/` turns SDL events into our own: keys as HID usages with modifiers and repeat, text in UTF-8, mouse in physical pixels, the wheel in float notches. `code` strings, `key`, wheel pixels and the IME come with DOM events (phase 7) and text fields; cursors with CSS (phase 3).
- **Cost:** idle, no CPU and no wakes; RAM two window-sized buffers (ours and the DIB, 16.6 MB at 1080p) plus DWM's copy; per frame, copying the damaged pixels once more. Measured with the step: RAM, and wakes per second with `IdleWakeups`.
