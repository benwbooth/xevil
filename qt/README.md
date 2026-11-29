# Qt6 port scaffold (phase 3)

`cmn/` game logic is kept untouched. `qt/` will implement the same
`Ui`/`Viewport`/`Xvars`/`SoundManager` contract currently in `x11/`
(see `docs/MODERNIZATION.md` interface inventory), with:

- `QtViewport : QWidget` per player, `QPainter` + `QImage` (XPM loads
  natively via `QImage::fromData`), `QTimer` game loop replacing
  `x11/main.cpp` (`Game::pre_clock -> drain Qt events ->
  Game::post_clock -> Game::yield`).
- `QKeyEvent` -> `Ui::key_event` (`KeySym` replaced by `Qt::Key`),
  reusing `KeyState`/`KeyDispatcher` (`cmn/ui_cmn.*` portable, keep).
- `CMN_DRAWABLE=QImage*`, `CMN_IMAGEDATA{ QPixmap pixmap,mask }`,
  `CMN_BITS_ID=const char*`, `CMN_EVENTDATA=QEvent*`,
  `CMN_COLOR=QString` (full switch in `qt/xdata_qt.h`).
- Audio/gamepad: reuse `sdl/` (`SdlSoundManager`,
  `XevilGamepadManager`) — Qt handles windowing, SDL handles
  audio/pads. MIDI via SDL_mixer + FluidSynth/Timidity; OGG conversion
  later.
- Menus/status/message-bar (`x11/panel.*`): `QMenuBar` + `QLabel`/
  `QLineEdit` widgets.

Start from `x11/ui.h`, `x11/viewport.h`, `x11/xdata.h`, `x11/draw.cpp`,
`x11/xdata.cpp` as reference; port file-by-file, keeping method names
so `cmn/game.cpp` needs only `#if QT` include switches.

Build (planned): `cmake -B build -DXEVIL_QT=ON && cmake --build build`
producing `xevil-qt`. Nix: `nix run .#xevil-qt`.
