# XEVIL SDL helpers — audio + gamepad for Linux/Qt port.

- `xevil_sdl_sound.h/.cpp`: `SdlSoundManager`, API-compatible with
  `win32/sound.h` subset used by `cmn/game.cpp`. Plays
  `../assets/sounds/*.wav` (SFX) and `../assets/music/*.mid` (music)
  via SDL2_mixer. All failures degrade to no-op `False`.
- `xevil_gamepad.h/.cpp`: `XevilGamepadManager`, polls SDL2
  GameControllers and emits `UI_KEYS_*` virtual keys
  (`0..UI_KEYS_MAX-1`, see `cmn/coord.h`) via callback.
  Inject at `Viewport::receive_key(key,down)` / `KeyState::set`
  to reuse `KeyDispatcher` latch logic.

## Wiring (phase 2, not yet in `cmn/game.cpp`)

In `x11/sound.h`:

```c
#ifdef XEVIL_SDL_AUDIO
#include "../sdl/xevil_sdl_sound.h"
typedef SdlSoundManager SoundManager;
#else
// ... existing dummy ...
#endif
```

In `cmn/game.cpp`, broaden guards:

```c
#if WIN32 || defined(XEVIL_SDL_AUDIO)
```

and add `musictype`/`mididirectory` members to `Game` + `UIsettings`
(see `win32/ui.h:85-101`) for the X11/SDL build. Then:

- `Game::play_sounds()` drains `SoundManager::getEvent()` and calls
  `playSoundById(pan,vol)` with distance attenuation (copy WIN32 block,
  replace `CString` with `const char*`).
- `Game::start/stop_soundtrack()` calls `playMidi/stopMIDI` from style
  `get_midisoundtrack()` (`cmn/game_style.cpp`).
- Poll `XevilGamepadManager::poll()` once per turn in `Game::post_clock`
  or `Viewport::post_clock`, forwarding to `receive_key`.

See `docs/MODERNIZATION.md`.
