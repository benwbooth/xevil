# XEVIL SDL helpers - audio + gamepad for Linux/Qt port.

- `xevil_sdl_sound.h/.cpp`: `SoundManager`, API-compatible with
  `win32/sound.h` subset used by `cmn/game.cpp`. SFX plays
  `../assets/sounds/*.wav` via SDL2_mixer (bounded `Mix_Chunk` cache).
  Music plays `../assets/music/*.mid` rendered through an OPL3
  (YMF262) emulator (libADLMIDI, DosBox core, embedded GM bank)
  when built with `-DXEVIL_OPL3=ON`, else SDL_mixer. All failures
  degrade to no-op, never crashing the game loop.
- `xevil_gamepad.h/.cpp`: `XevilGamepadManager`, polls SDL2
  GameControllers and emits `UI_KEYS_*` virtual keys
  (`0..UI_KEYS_MAX-1`, see `cmn/coord.h`) via callback.
  Injected at `Ui::poll_gamepad()` (pad 0 -> viewport 0,
  pad 1 -> viewport 1) via `Viewport::receive_key`, preserving
  `KeyDispatcher` latch logic.

## Wiring (done in `cmn/game.cpp`, `x11/ui.cpp`)

- `x11/sound.h` includes the SDL backend when `XEVIL_SDL_AUDIO`.
- `cmn/game.cpp` guards broadened to
  `#if WIN32 || defined(XEVIL_SDL_AUDIO)`; `Game` + `UIsettings`
  carry `musictype`/`mididirectory` on SDL builds.
- `Ui::post_clock()` polls the gamepad before dispatching keys.

See `docs/MODERNIZATION.md`.
