# XEvil modernization plan: Qt6 + SDL2 audio + gamepad, Wayland-safe

Status: foundation landed on `modern-qt` branch. Full Qt viewport port is
phased; legacy X11 still builds and runs.

## Why

Upstream `xevil` is X11-only (Xlib/Xpm, bitmap `6x13`/`9x15` fonts via
`xset +fp`, `XNextEvent` loop in `x11/main.cpp`). That breaks on modern
systems:

- Wayland has no `xset +fp` font path; XWayland font handling is fragile.
- Nix sandbox + `xset` wrapper fails when no X server is running.
- `x11/sound.h` is a no-op stub; all `Game::play_sounds`,
  `start/stop_soundtrack` are `#if WIN32`-guarded (`cmn/game.cpp`).
- No gamepad: input is `KeySym -> keycode -> KeyState -> KeyDispatcher`
  only (`x11/ui.cpp`, `x11/viewport.cpp`, `cmn/ui_cmn.cpp`).
- Old `Makefile`/`config.mk` assumes `HOSTTYPE`, `-m64`, X11R6 paths;
  breaks on GCC 15 (e.g. `<strstream>`, implicit includes).

Goal: Qt6 for windowing/rendering (Wayland-native), SDL2 for audio +
gamepad, keep `cmn/` game logic untouched.

## Interface inventory (from source)

- `Game` owns `Ui *ui; SoundManager soundManager; World; Locator`
  (`cmn/game.h`). Qt backend must implement the `Ui` contract:
  lifecycle, viewports, `get_settings -> UImask`, `set_*`, `set_keyset`,
  `pre_clock/post_clock/process_event`, `IDifficultyCallback`,
  `IStyleInfo`, `IKeyObserver`.
- `Viewport`: `dispatch/receive_key/pre_clock/post_clock/process_event`,
  `SmallViewport`/`LargeViewport` sizes, scroller, tick renderer.
  See `x11/viewport.h`, `x11/ui.h`.
- Input: `IT_CENTER, IT_R..IT_UP_R (8-way), IT_WEAPON_CENTER/CHANGE/DROP,
  IT_ITEM_USE/CHANGE/DROP, IT_CHAT` bindable (`< UI_KEYS_MAX`);
  `IT_WEAPON_R..` synthesized. Flow:
  `keycode -> Ui::key_event -> Viewport::receive_key -> KeyState ->
  KeyDispatcher::clock -> Viewport::dispatch -> Human::set_command`.
  Gamepad should inject at `receive_key`/`KeyState::set` to reuse latch,
  diagonal, priority logic.
- Sound (Win32 reference `win32/sound.h`): `submitRequest/getEvent/
  clearRegisteredSounds/playSoundById(pan,vol)/playMidi/stop* /
  requestCDTrack/.../setKeyPosition...`. X11 stub is no-op.
  Assets: `assets/SOUNDMAP.md`, `assets/sounds/*.wav`,
  `assets/music/*.mid` (from `win32/res/`).
- Rendering: `CMN_DRAWABLE=Drawable`, `CMN_IMAGEDATA{Pixmap,mask}`,
  `CMN_BITS_ID=char* (XPM)`, `Xvars::load_pixmap (XpmCreatePixmapFromData
  + unstretch halve)`, `draw.cpp` tile/clip/mask idiom, `Wxdata/OLxdata/
  FireXdata/ProtectionXdata/MovingXdata` caches, `stretch==2/1`.

## Phases

1. **Foundation (done in this commit):**
   - `assets/sounds/`, `assets/music/`, `assets/SOUNDMAP.md`.
   - `sdl/` SDL2_mixer sound + SDL2 gamepad (drop-in, X11-compatible).
   - `CMakeLists.txt` modern build (GCC 15, Nix).
   - `qt/README.md` scaffold + `docs/` notes.
   - `xevil-nix/flake.nix` Wayland-safe wrapper + SDL outputs.
2. **SDL audio/gamepad wired to X11 (done):**
   - `x11/sound.h` uses `sdl/` backend when `XEVIL_SDL_AUDIO=1`;
     `Game::play_sounds/start/stop` enabled with
     `#if WIN32 || defined(XEVIL_SDL_AUDIO)`.
   - SFX via SDL2_mixer WAV chunks; music MIDIs render through an
     OPL3 emulator (libADLMIDI, DosBox core) when `XEVIL_OPL3=1`.
   - SDL GameController polled each turn in `Ui::post_clock`, mapped
     to `UI_KEYS_*`, delivered via `Viewport::receive_key`.
3. **Qt6 shell (done):**
   - `qt/` implements the same `Ui`/`Viewport`/`Xvars`/`SoundManager`
     contract as `x11/` with canvas rendering (`QImage` + `QPainter`),
     button-strip menus + popup `QMenu`s (a `QMenuBar` crashes some Qt
     platform plugins), `QKeyEvent` input with rebindable keymaps,
     learn-controls/help/license dialogs. SDL audio/gamepad reused.
   - `cmn/` includes stay backend-agnostic via `-Iqt` include order.
4. **Polish:** volume settings UI, controller remap persistence,
   Wayland CI test, gamepad udev rules. (No OGG conversion needed -
   music renders via OPL3.)

## Build

Legacy: `make x11/REDHAT_LINUX` (still works, needs X11 + bitmap fonts).

Modern (new):

```sh
cmake -B build -DXEVIL_SDL_AUDIO=ON -DXEVIL_GAMEPAD=ON
cmake --build build
./build/xevil --help
```

Nix: `nix run ./xevil-nix#xevil-sdl -- --help`
(see `~/src/xevil-nix/flake.nix`).

## Gamepad default map

- Left stick / D-pad: movement (`IT_R..IT_UP_R`, `IT_CENTER` idle).
- Right stick / ABXY: weapon aim (`IT_WEAPON_*` via `WEAPON_CENTER` latch).
- RT / A: `IT_WEAPON_CENTER` (fire), LB/RB: `IT_WEAPON_CHANGE/DROP`.
- LT / Y: `IT_ITEM_USE`, Select/Start: `IT_ITEM_CHANGE/DROP`,
  Back: `IT_CHAT`, Start: pause.
- Injected via `receive_key(key,down)`, preserving `KeyDispatcher`.

See `sdl/xevil_gamepad.h` and subagent input audit.
