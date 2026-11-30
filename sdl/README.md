# XEVIL SDL helpers - audio + gamepad for Linux/Qt port.

All SDL code here targets SDL3 (one generation only: SDL2 and SDL3
export the same symbol names, so they must never link together).

- `xevil_sdl_sound.h/.cpp`: `SoundManager`, API-compatible with
  `win32/sound.h` subset used by `cmn/game.cpp`. SFX plays
  `../assets/sounds/*.wav` (decoded + resampled, overlapped on a pool
  of streams). Music plays `../assets/music/*.mid` rendered through an
  OPL3 (YMF262) emulator (libADLMIDI, DosBox core, embedded GM bank)
  when built with `-DXEVIL_OPL3=ON`, else silent. Music is pumped once
  per turn from `Ui::post_clock`. All failures degrade to silent
  no-op, never crashing the game loop.
- `xevil_gamepad.h/.cpp`: `XevilGamepadManager`, polls SDL3 gamepads
  and emits `UI_KEYS_*` virtual keys (`0..UI_KEYS_MAX-1`, see
  `cmn/coord.h`) via callback. Injected at `Ui::poll_gamepad()`
  (pad 0 -> viewport 0, pad 1 -> viewport 1) via
  `Viewport::receive_key`, preserving `KeyDispatcher` latch logic.
- Hotplug: the pad list is re-scanned every turn, so controllers
  connected after launch are picked up. Found pads are logged to
  stderr with mapping status.
- Steam Controller 2 / Steam Input notes: SDL3's controller database
  knows current pads (incl. SC2). If Steam runs with Steam Input
  enabled, it may hide the physical pad and expose a virtual Xbox
  pad instead - that virtual pad works too, but button names follow
  the Xbox layout. If a pad shows as "NO MAPPING", add an entry via
  the `SDL_GAMECONTROLLERCONFIG` env var (see upstream
  gamecontrollerdb.txt format).

## Wiring (done in `cmn/game.cpp`, `x11/ui.cpp`, `qt/ui_qt.cpp`)

- `x11/sound.h` / `qt/sound.h` include the SDL backend when
  `XEVIL_SDL_AUDIO`.
- `cmn/game.cpp` guards broadened to
  `#if WIN32 || defined(XEVIL_SDL_AUDIO)`; `Game` + `UIsettings`
  carry `musictype`/`mididirectory` on SDL builds.
- `Ui::post_clock()` pumps music and polls the gamepad before
  dispatching keys.

See `docs/MODERNIZATION.md`.
