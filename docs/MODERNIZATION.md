# XEvil modernization: Qt6 + SDL3 audio + gamepad, Wayland-native

Status: implemented on `modern-qt` branch (`xevil` Qt6 app,
`xevil-sdl` X11 app). Legacy X11 makefiles still build.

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

Goal: Qt6 for windowing/rendering (Wayland-native), SDL3 for audio +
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

1. **Foundation:**
   - `assets/sounds/`, `assets/music/`, `assets/SOUNDMAP.md`.
   - `sdl/` SDL3 sound (streams) + SDL3 gamepad (drop-in, X11-compatible).
   - `CMakeLists.txt` modern build (GCC 15, Nix).
   - `qt/` full Qt6 frontend (see below).
   - `xevil-nix/flake.nix` with Wayland-native `xevil-qt` package.
2. **Audio/gamepad wired in:**
   - `x11/sound.h`, `qt/sound.h` use `sdl/` backend when
     `XEVIL_SDL_AUDIO=1`; `Game::play_sounds/start/stop` enabled with
     `#if WIN32 || defined(XEVIL_SDL_AUDIO)`.
   - SFX are decoded WAVs played on a pool of SDL audio streams with
     per-shot DirectSound-style volume/pan; music MIDIs render through
     an OPL3 emulator (libADLMIDI, DosBox core) when `XEVIL_OPL3=1.
   - `SoundNames::lookup()` returns non-zero on SDL builds so the
     `Locator::submitSoundRequest()` filter passes sounds (it was 0
     on X11, muting all SFX).
   - SDL gamepad polled every gamepad-tick (dedicated 30 ms timer, so
     modal dialogs stay drivable), hotplug rescan, mapped to
     `UI_KEYS_*`, delivered via `Viewport::receive_key`.
   - Controller can start the game (demo -> game), unpause, drive
     license/help/controls dialogs, and the difficulty prompt.
3. **Qt6 shell:**
   - `qt/` implements the same `Ui`/`Viewport`/`Xvars`/`SoundManager`
     contract as `x11/` with canvas rendering (`QImage` + `QPainter`),
     native `QMenuBar` (button-strip fallback where it crashes:
     offscreen/minimal), in-window hamburger menu, widget HUD,
     dark Fusion theme, resizable + fullscreen.
   - `QKeyEvent` input with rebindable keymaps (learn-controls dialog),
     license/help dialogs, all gamepad-operable.
   - `cmn/` includes stay backend-agnostic via `-Iqt` include order.
4. **Polish:** volume settings UI, controller remap persistence,
   Wayland CI test, gamepad udev rules. (No OGG conversion needed -
   music renders via OPL3.)

## Build

Legacy: `make x11/REDHAT_LINUX` (still works, needs X11 + bitmap fonts).

Modern (new):

```sh
cmake -B build -DXEVIL_SDL_AUDIO=ON -DXEVIL_GAMEPAD=ON -DXEVIL_OPL3=ON -DXEVIL_QT=ON
cmake --build build
./build/xevil --help
```

Nix: `nix run ~/src/xevil-nix#xevil-qt -- --help` (native Wayland),
`nix run ~/src/xevil-nix#xevil-sdl -- --help` (X11).

## Gamepad default map

- Left stick / D-pad: movement (`IT_R..IT_UP_R`, `IT_CENTER` idle).
- Twin-stick fire: right stick fires in its direction; RT fires in
  the facing/last direction. Implemented as direction keys plus
  `IT_WEAPON_CENTER`, so `KeyDispatcher` produces `IT_WEAPON_<dir>`
  shots — 8 directions, the same as keyboard fire+direction. Fire
  shoots your weapon, and punches with empty hands.
- Face-button inventory: A uses items, X changes items, B drops
  items, Y changes weapons (Halo-style). Duplicates: LT uses items,
  LB/RB change/drop weapons, BACK changes items.
- START: system button (pause/dialog-OK on Qt via a separate sink).
- Guide: `IT_CHAT` (chat box). Menus: hamburger button top-left, F1 or START pauses.
- Any pad button starts the game from the attract demo and unpauses.
- Injected via `receive_key(key,down)`, preserving `KeyDispatcher`.

See `sdl/xevil_gamepad.h`.
