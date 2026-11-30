// Qt Ui implementation: viewports, settings, keymaps, dialogs, gamepad.
// Mirrors x11/ui.cpp behavior without Xlib.

#include "ui.h"

#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QHeaderView>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QPushButton>
#include <QStringList>
#include <QTableWidget>
#include <QTextEdit>
#include <QTimer>
#include <QVBoxLayout>

#include <strstream>

#include "../sdl/xevil_gamepad.h"
#include "l_agreement.h"

// Seconds a locator message stays on the message bar (X11 parity).
#define MESSAGE_TIME 9

using namespace std;

char *Ui::keysNames[UI_KEYS_MAX] = {
    "center",     "right",        "down_right", "down",
    "down_left",  "left",         "up_left",    "up",
    "up_right",   "weapon_use",   "weapon_change", "weapon_drop",
    "item_use",   "item_change",  "item_drop",  "chat",
};

Boolean Ui::largeViewport = True;
Boolean Ui::smoothScroll = True;

static void add_binding(QList<QtBinding> &list, int key,
                        unsigned int mods = 0) {
  QtBinding b;
  b.key = key;
  b.mods = mods;
  list.append(b);
}

Ui::Ui(int *agc, char **agv, WorldP w, LocatorP l, char **d_names,
       char *font_name, SoundManager *sm,
       const DifficultyLevel dLevels[], RoleType rType) {
  argc = *agc;
  argv = agv;
  displayNames = d_names;
  fontName = Utils::strdup(font_name ? font_name : "");
  difficultyLevels = dLevels;
  soundManager = sm;

  world = w;
  locator = l;

  settingsChanges = UInone;
  otherInput = False;
  pause = False;
  roleType = rType;

  for (int n = 0; n < Xvars::DISPLAYS_MAX; n++) {
    keysetSet[n] = False;
  }
  for (int dpyNum = 0; dpyNum < Xvars::DISPLAYS_MAX; dpyNum++) {
    vIndexNum[dpyNum] = vIndexMax[dpyNum] = 0;
  }

  difficulty = DIFF_NONE;  // Not yet set.
  promptSelection = DIFF_NORMAL;

  init_qt(font_name);

#ifdef XEVIL_GAMEPAD
  // Open the pad and start polling BEFORE the license dialog: modal
  // dialogs run nested event loops, and the QTimer keeps firing there,
  // so gamepad dialog navigation works everywhere.
  gamepadMgr = NULL;
  padTimer = NULL;
  {
    XevilGamepadManager *mgr = new XevilGamepadManager();
    mgr->open();
    gamepadMgr = (void *)mgr;
  }
  padTimer = new QTimer();
  connect(padTimer, &QTimer::timeout, [this]() { this->poll_gamepad(); });
  padTimer->start(30);
#endif

  // License agreement (Qt dialog instead of the X11 one).
  run_license_dialog(argc, argv);

  // Stretch after the license choice, like X11.
  xvars.stretch = (largeViewport ? 2 : 1);

  // Must be called before ViewportInfo is used (Role needs it).
  Viewport::init_viewport_info(largeViewport, smoothScroll);

  // Add viewport number zero.
  add_viewport();
}

Ui::~Ui() {
#ifdef XEVIL_GAMEPAD
  if (padTimer) {
    padTimer->stop();
    delete padTimer;
    padTimer = NULL;
  }
  delete (XevilGamepadManager *)gamepadMgr;
  gamepadMgr = NULL;
#endif
  for (int n = 0; n < viewports.length(); n++) {
    delete (Viewport *)viewports.get(n);
  }
  Utils::freeif(fontName);
}

void Ui::init_qt(char *) {
  // Monospace UI font mirroring the X11 6x13 bitmap font.
  QFont fixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
  fixed.setPixelSize(13);
  xvars.font = fixed;
  QFont big = fixed;
  big.setPixelSize(18);
  big.setBold(True);
  xvars.bigFont = big;

  QFontMetrics fm(fixed);
  xvars.fontSize.setWidth(fm.horizontalAdvance(QLatin1Char('M')));
  xvars.fontSize.setHeight(fm.lineSpacing());
  QFontMetrics bfm(big);
  xvars.bigFontSize.setWidth(bfm.horizontalAdvance(QLatin1Char('M')));
  xvars.bigFontSize.setHeight(bfm.lineSpacing());

  xvars.white = QColor(Qt::white);
  xvars.black = QColor(Qt::black);
  xvars.red = xvars.alloc_named_color("red2", xvars.white);
  xvars.green = xvars.alloc_named_color("green1", xvars.white);
  xvars.arenaTextColor = xvars.alloc_named_color("red2", xvars.white);
  xvars.windowBg = xvars.alloc_named_color(Xvars_WINDOW_BG_COLOR);
  xvars.windowBorder = xvars.alloc_named_color(Xvars_WINDOW_BORDER_COLOR);
  for (int d = 0; d < Xvars::HUMAN_COLORS_NUM; d++) {
    xvars.humanColors[d] =
        xvars.alloc_named_color(Xvars::humanColorNames[d], xvars.white);
  }

  xvars.stretch = 1;
  xvars.dpyMax = 1;
}

void Ui::run_license_dialog(int argc, char **argv) {
  // -accept_agreement is handled by Game before Ui exists; also honor
  // it here directly from argv.
  for (int n = 0; n < argc; n++) {
    if (!strcmp(argv[n], "-accept_agreement")) {
      return;
    }
  }

  QDialog dlg;
  dlg.setWindowTitle(tr("XEvil License Agreement"));
  QVBoxLayout *layout = new QVBoxLayout(&dlg);

  int lngth = 0;
  const char *text = LAgreement::get_text();
  (void)lngth;
  QTextEdit *view = new QTextEdit(&dlg);
  view->setReadOnly(True);
  view->setFont(xvars.font);
  view->setPlainText(text ? QString::fromUtf8(text) : QString());
  view->setMinimumSize(72 * xvars.fontSize.width(),
                       25 * xvars.fontSize.height());
  layout->addWidget(view);

  QCheckBox *large = new QCheckBox(tr("Large viewport"), &dlg);
  large->setChecked(largeViewport);
  layout->addWidget(large);
  QCheckBox *smooth = new QCheckBox(tr("Smooth scroll"), &dlg);
  smooth->setChecked(smoothScroll);
  layout->addWidget(smooth);
  QCheckBox *drawBg = new QCheckBox(tr("Draw backgrounds"), &dlg);
  drawBg->setChecked(!Viewport::get_reduce_draw());
  layout->addWidget(drawBg);

  QDialogButtonBox *buttons = new QDialogButtonBox(&dlg);
  QPushButton *accept = buttons->addButton(tr("Accept"),
                                           QDialogButtonBox::AcceptRole);
  // Default button so keyboard/gamepad Enter activates it.
  accept->setDefault(True);
  buttons->addButton(tr("Reject"), QDialogButtonBox::RejectRole);
  layout->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

  if (dlg.exec() != QDialog::Accepted) {
    exit(1);
  }
  largeViewport = large->isChecked() ? True : False;
  smoothScroll = smooth->isChecked() ? True : False;
  Viewport::set_reduce_draw(drawBg->isChecked() ? False : True);
}

// ---------------------------------------------------------------------------
// Viewports.
// ---------------------------------------------------------------------------

int Ui::add_viewport() {
  assert(viewports.length() < UI_VIEWPORTS_MAX);
  int viewportNum = viewports.length();

  int dpyNum = 0;
  vIndex[dpyNum][vIndexNum[dpyNum]] = viewportNum;
  vIndexNum[dpyNum]++;
  vIndexMax[dpyNum] = UI_VIEWPORTS_MAX;

  Viewport *vPort =
      new Viewport(xvars, world, locator, largeViewport, smoothScroll,
                   roleType, this, this, this, this, viewportNum,
                   difficultyLevels);
  assert(vPort);
  viewports.add((void *)vPort);
  vPort->setup_menus();
  vPort->show();
  return viewportNum;
}

void Ui::del_viewport() {
  assert(viewports.length() > 1);
  Viewport *vPort = (Viewport *)viewports.get(viewports.length() - 1);

  // Delete from list of all viewports.
  viewports.del(viewports.length() - 1);

  // Keep map from display to viewports in synch (single display).
  vIndexNum[0]--;

  vPort->hide();
  delete vPort;
}

int Ui::get_viewports_num() { return viewports.length(); }

int Ui::get_viewports_num_on_dpy(int dpyNum) { return vIndexNum[dpyNum]; }

int Ui::get_viewport_on_dpy(int dpyNum, int v) { return vIndex[dpyNum][v]; }

int Ui::get_dpy_num(int) { return 0; }

void Ui::register_intel(int n, IntelP intel) {
  assert(n >= 0 && n < viewports.length());
  Viewport *vPort = (Viewport *)viewports.get(n);
  vPort->register_intel(n, intel);
}

void Ui::demo_reset() {
  for (int n = 0; n < viewports.length(); n++) {
    ((Viewport *)viewports.get(n))->reset();
  }
}

void Ui::reset() {
  demo_reset();
  Viewport::accept_input();
}

void Ui::set_redraw_arena() {
  for (int n = 0; n < viewports.length(); n++) {
    ((Viewport *)viewports.get(n))->set_redraw_arena();
  }
}

// ---------------------------------------------------------------------------
// Settings.
// ---------------------------------------------------------------------------

UImask Ui::get_settings(UIsettings &s) {
  s = settings;
  UImask tmp = settingsChanges;
  settingsChanges = UInone;
  return tmp;
}

void Ui::set_humans_num(int val) {
  Viewport *vPort = (Viewport *)viewports.get(0);
  settings.humansNum = val;
  vPort->set_menu_humans_num(val);
}

void Ui::set_enemies_num(int val) {
  Viewport *vPort = (Viewport *)viewports.get(0);
  settings.enemiesNum = val;
  vPort->set_menu_enemies_num(val);
}

void Ui::set_enemies_refill(Boolean val) {
  Viewport *vPort = (Viewport *)viewports.get(0);
  settings.enemiesRefill = val;
  vPort->set_enemies_refill(val);
}

void Ui::set_style(GameStyleType style) {
  Viewport *vPort = (Viewport *)viewports.get(0);
  settings.style = style;
  vPort->set_style_and_role_type(style, roleType);
}

void Ui::set_quanta(Quanta quanta) {
  Viewport *vPort = (Viewport *)viewports.get(0);
  settings.quanta = quanta;
  vPort->set_quanta(quanta);
}

void Ui::set_cooperative(Boolean val) {
  Viewport *vPort = (Viewport *)viewports.get(0);
  settings.cooperative = val;
  vPort->set_cooperative(val);
}

void Ui::set_track_volume(int v) {
  settings.trackvol = v;
  if (soundManager) {
    soundManager->setTrackVolume(v);
  }
}

void Ui::set_sound_volume(int v) {
  settings.soundvol = v;
  if (soundManager) {
    soundManager->setEffectsVolume(v);
  }
}

void Ui::set_sound_onoff(Boolean v) {
  settings.sound = v;
  if (soundManager) {
    soundManager->turnOnoff(v);
  }
}

#ifdef XEVIL_SDL_AUDIO
void Ui::set_musictype(UIsettings::SOUNDTRACKTYPE t) { settings.musictype = t; }
#endif

void Ui::set_humans_playing(int val) {
  for (int n = 0; n < viewports.length(); n++) {
    ((Viewport *)viewports.get(n))->set_humans_playing(val);
  }
}

void Ui::set_enemies_playing(int val) {
  for (int n = 0; n < viewports.length(); n++) {
    ((Viewport *)viewports.get(n))->set_enemies_playing(val);
  }
}

void Ui::set_level(const char *val) {
  for (int n = 0; n < viewports.length(); n++) {
    ((Viewport *)viewports.get(n))->set_level(val);
  }
}

void Ui::set_input(int n, UIinput inpt) {
  assert(n >= 0 && n < viewports.length());
  ((Viewport *)viewports.get(n))->set_input(inpt);
}

void Ui::set_pause(Boolean val) {
  if (pause == val) {
    return;
  }
  pause = val;
  for (int n = 0; n < viewports.length(); n++) {
    Viewport *vPort = (Viewport *)viewports.get(n);
    if (val) {
      vPort->clear_all();
    } else {
      vPort->unclear_all();
    }
  }
}

void Ui::set_prompt_difficulty() {
  difficulty = DIFF_NONE;
  promptSelection = DIFF_NORMAL;
  for (int n = 0; n < viewports.length(); n++) {
    ((Viewport *)viewports.get(n))->set_prompt_difficulty(True);
  }
}

void Ui::prompt_cycle(int dir) {
  promptSelection += dir;
  while (promptSelection < 0) {
    promptSelection += DIFFICULTY_LEVELS_NUM;
  }
  promptSelection %= DIFFICULTY_LEVELS_NUM;
}

void Ui::prompt_confirm() { change_difficulty(promptSelection); }

Boolean Ui::prompt_handle(int key, Boolean down) {
  // Gamepad virtual keys while the difficulty prompt is up.
  // Fire (right stick/RT) confirms via IT_WEAPON_CENTER; left
  // stick/d-pad moves the selection.
  if (!down) {
    return True;
  }
  switch (key) {
  case IT_R:
  case IT_DN_R:
  case IT_DN:
  case IT_UP_R:
    prompt_cycle(1);
    break;
  case IT_L:
  case IT_DN_L:
  case IT_UP_L:
  case IT_UP:
    prompt_cycle(-1);
    break;
  case IT_WEAPON_CENTER:
    prompt_confirm();
    break;
  default:
    break;
  }
  return True;
}

void Ui::unset_prompt_difficulty() {
  for (int n = 0; n < viewports.length(); n++) {
    ((Viewport *)viewports.get(n))->set_prompt_difficulty(False);
  }
}

void Ui::change_difficulty(int val) { difficulty = val; }

GameStyleType Ui::get_game_style_type() { return settings.style; }

// ---------------------------------------------------------------------------
// Keymaps.
// ---------------------------------------------------------------------------

void Ui::set_keyset(int dpyNum, UIkeyset) {
  // Default Qt bindings. P1 (right) mirrors the X11 linux numpad map
  // plus arrows/WASD aliases; P2 (left) mirrors keys_left_all.
  for (int k = 0; k < UI_KEYS_MAX; k++) {
    keyBindings[UI_KEYS_RIGHT][k].clear();
    keyBindings[UI_KEYS_LEFT][k].clear();
  }

  QList<QtBinding> &R = *keyBindings[UI_KEYS_RIGHT];
  (void)R;
  // Right-hand (P1) bindings.
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_CENTER], Qt::Key_5);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_R], Qt::Key_Right);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_R], Qt::Key_6);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_R], Qt::Key_D);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_DN_R], Qt::Key_3);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_DN], Qt::Key_Down);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_DN], Qt::Key_2);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_DN], Qt::Key_S);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_DN_L], Qt::Key_1);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_L], Qt::Key_Left);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_L], Qt::Key_4);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_L], Qt::Key_A);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_UP_L], Qt::Key_7);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_UP], Qt::Key_Up);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_UP], Qt::Key_8);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_UP], Qt::Key_W);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_UP_R], Qt::Key_9);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_WEAPON_CENTER], Qt::Key_Insert);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_WEAPON_CENTER], Qt::Key_Return);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_WEAPON_CHANGE], Qt::Key_Home);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_WEAPON_DROP], Qt::Key_PageUp);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_ITEM_USE], Qt::Key_Delete);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_ITEM_CHANGE], Qt::Key_End);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_ITEM_DROP], Qt::Key_PageDown);
  add_binding(keyBindings[UI_KEYS_RIGHT][IT_CHAT], Qt::Key_Space);

  // Left-hand (P2) bindings mirror X11 keys_left_all.
  add_binding(keyBindings[UI_KEYS_LEFT][IT_CENTER], Qt::Key_L);
  add_binding(keyBindings[UI_KEYS_LEFT][IT_R], Qt::Key_Semicolon);
  add_binding(keyBindings[UI_KEYS_LEFT][IT_DN_R], Qt::Key_Slash);
  add_binding(keyBindings[UI_KEYS_LEFT][IT_DN], Qt::Key_Period);
  add_binding(keyBindings[UI_KEYS_LEFT][IT_DN_L], Qt::Key_M);
  add_binding(keyBindings[UI_KEYS_LEFT][IT_DN_L], Qt::Key_Comma);
  add_binding(keyBindings[UI_KEYS_LEFT][IT_L], Qt::Key_K);
  add_binding(keyBindings[UI_KEYS_LEFT][IT_UP_L], Qt::Key_I);
  add_binding(keyBindings[UI_KEYS_LEFT][IT_UP], Qt::Key_O);
  add_binding(keyBindings[UI_KEYS_LEFT][IT_UP_R], Qt::Key_P);
  add_binding(keyBindings[UI_KEYS_LEFT][IT_UP_R], Qt::Key_BracketLeft);
  add_binding(keyBindings[UI_KEYS_LEFT][IT_WEAPON_CENTER], Qt::Key_A);
  add_binding(keyBindings[UI_KEYS_LEFT][IT_WEAPON_CHANGE], Qt::Key_S);
  add_binding(keyBindings[UI_KEYS_LEFT][IT_WEAPON_DROP], Qt::Key_D);
  add_binding(keyBindings[UI_KEYS_LEFT][IT_ITEM_USE], Qt::Key_Z);
  add_binding(keyBindings[UI_KEYS_LEFT][IT_ITEM_CHANGE], Qt::Key_X);
  add_binding(keyBindings[UI_KEYS_LEFT][IT_ITEM_DROP], Qt::Key_C);
  add_binding(keyBindings[UI_KEYS_LEFT][IT_CHAT], Qt::Key_F3);

  keysetSet[dpyNum] = True;
}

void Ui::rebind_key(int input, int key, const QtBinding &binding) {
  assert(input == UI_KEYS_RIGHT || input == UI_KEYS_LEFT);
  assert(key >= 0 && key < UI_KEYS_MAX);
  keyBindings[input][key].clear();
  keyBindings[input][key].append(binding);
}

void Ui::key_event(int qtKey, unsigned int qtMods, Boolean down) {
  Boolean found = False;
  unsigned int nm = qtMods & ~Qt::KeypadModifier;

  for (int vNum = 0; vNum < viewports.length(); vNum++) {
    Viewport *vPort = (Viewport *)viewports.get(vNum);
    UIinput input = vPort->get_input();
    if (input != UI_INPUT_NONE) {
      for (int key = 0; key < UI_KEYS_MAX; key++) {
        const QList<QtBinding> &list = keyBindings[input][key];
        for (int i = 0; i < list.size(); i++) {
          if (list[i].key == qtKey && list[i].mods == nm) {
            found = True;
            vPort->receive_key(key, down);
          }
        }
      }
    }
  }

  if (down) {
    // Any key starts a real game from the attract demo (Qt modern UX;
    // X11 legacy only used Space to cycle demos). Harmless during play:
    // other_input is ignored except in demo/gameOver states.
    otherInput = True;
    if (!found) {
      // Undocumented pause key feature (X11 parity).
      if (qtKey == Qt::Key_F1) {
        fprintf(stderr, "xevil: F1 requests pause\n");
        settingsChanges |= UIpause;
        settings.pause = True;
      }
    }
  }
}

Boolean Ui::paused_input(Boolean down) {
  // Any key press while paused unpauses (X11 parity); swallow the key.
  if (pause && down) {
    settingsChanges |= UIpause;
    settings.pause = False;
    return True;
  }
  return False;
}

// ---------------------------------------------------------------------------
// Events and clocks.
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Events + clocks.
// ---------------------------------------------------------------------------

void Ui::process_event(int, CMN_EVENTDATA event) {
  if (!event) {
    return;
  }
  key_event(event->qtKey, event->qtMods, event->down);
}

void Ui::set_message(const char *message) {
  for (int n = 0; n < viewports.length(); n++) {
    ((Viewport *)viewports.get(n))->set_message(message);
  }
}

void Ui::pre_clock() {
  if (!pause) {
    otherInput = False;

    // Display new arena messages.
    char *arenaMsg;
    Boolean exclusive;
    do {
      IntelId msgTarget;
      Quanta time;
      Boolean propagate;
      exclusive =
          locator->arena_message_deq(&arenaMsg, msgTarget, time, propagate);
      if (arenaMsg) {
        for (int n = 0; n < viewports.length(); n++) {
          Viewport *vPort = (Viewport *)viewports.get(n);
          IntelP intel = vPort->get_intel();
          if (!exclusive ||
              (intel && intel->get_intel_id() == msgTarget)) {
            if (time == -1) {
              time = UI_ARENA_MESSAGE_TIME;
            }
            vPort->set_arena_message(arenaMsg, time);
            if (exclusive) {
              break;
            }
          }
        }
        delete arenaMsg;
      }
    } while (arenaMsg);

    for (int n = 0; n < viewports.length(); n++) {
      ((Viewport *)viewports.get(n))->pre_clock();
    }

    if (messageTimer.ready()) {
      char *msg;
      if ((msg = locator->message_deq())) {
        set_message(msg);
        delete msg;
        messageTimer.set(MESSAGE_TIME);
      }
    }
    messageTimer.clock();
  }
}

void Ui::post_clock() {
  // Gamepad input is sampled by its own 30 ms timer (keeps working
  // inside modal dialogs' nested event loops).
#ifdef XEVIL_SDL_AUDIO
  if (soundManager) {
    soundManager->pumpMusic();
  }
#endif
  for (int n = 0; n < viewports.length(); n++) {
    ((Viewport *)viewports.get(n))->post_clock();
  }
}

#ifdef XEVIL_GAMEPAD
void Ui::poll_gamepad() {
  if (!gamepadMgr) {
    return;
  }
  XevilGamepadManager *mgr = (XevilGamepadManager *)gamepadMgr;

  // Modal dialog open (license/help/controls): drive it with the pad so
  // the game is fully controller-operable, even before any viewport
  // exists. Fire buttons/RT/START = activate, B/GUIDE = cancel,
  // LT = space, d-pad/stick = arrows, LB/RB = focus prev/next.
  if (QWidget *modal = QApplication::activeModalWidget()) {
    // Activation keys go to the dialog itself (dialog-level
    // accept/reject/default-button). Navigation keys go to the focused
    // widget so lists, checkboxes and tab order work.
    QObject *dialogTarget = modal;
    QObject *focusTarget = modal->focusWidget() ? (QObject *)modal->focusWidget()
                                                : (QObject *)modal;
    XevilGamepadManager::KeySink nav = [dialogTarget, focusTarget,
                                         this](int key, Boolean down) {
      // Activation keys go to the dialog itself (dialog-level
      // accept/reject/default-button). Navigation keys go to the
      // focused widget so lists, checkboxes and tab order work.
      QObject *tgt = focusTarget;
      int qk = 0;
      int mods = 0;
      switch (key) {
        case 1:  // IT_R
          qk = Qt::Key_Right;
          break;
        case 5:  // IT_L
          qk = Qt::Key_Left;
          break;
        case 7:  // IT_UP
          qk = Qt::Key_Up;
          break;
        case 3:  // IT_DN
          qk = Qt::Key_Down;
          break;
        case 2:  // IT_DN_R: right then down
          if (down) {
            QApplication::postEvent(focusTarget, new QKeyEvent(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier));
            QApplication::postEvent(focusTarget, new QKeyEvent(QEvent::KeyRelease, Qt::Key_Right, Qt::NoModifier));
          }
          qk = Qt::Key_Down;
          break;
        case 4:  // IT_DN_L
          if (down) {
            QApplication::postEvent(focusTarget, new QKeyEvent(QEvent::KeyPress, Qt::Key_Left, Qt::NoModifier));
            QApplication::postEvent(focusTarget, new QKeyEvent(QEvent::KeyRelease, Qt::Key_Left, Qt::NoModifier));
          }
          qk = Qt::Key_Down;
          break;
        case 6:  // IT_UP_L
          if (down) {
            QApplication::postEvent(focusTarget, new QKeyEvent(QEvent::KeyPress, Qt::Key_Left, Qt::NoModifier));
            QApplication::postEvent(focusTarget, new QKeyEvent(QEvent::KeyRelease, Qt::Key_Left, Qt::NoModifier));
          }
          qk = Qt::Key_Up;
          break;
        case 8:  // IT_UP_R
          if (down) {
            QApplication::postEvent(focusTarget, new QKeyEvent(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier));
            QApplication::postEvent(focusTarget, new QKeyEvent(QEvent::KeyRelease, Qt::Key_Right, Qt::NoModifier));
          }
          qk = Qt::Key_Up;
          break;
        case 9:   // fire (right stick/RT): activate default button
          tgt = dialogTarget;
          qk = Qt::Key_Return;
          break;
        case 12:  // use-item button (A/LT): space (toggles checkboxes)
          qk = Qt::Key_Space;
          break;
        case 13:  // BACK
        case 15:  // GUIDE
          tgt = dialogTarget;
          qk = Qt::Key_Escape;
          break;
        case 10:  // LB: focus previous
          qk = Qt::Key_Tab;
          mods = Qt::ShiftModifier;
          break;
        case 11:  // RB: focus next
          qk = Qt::Key_Tab;
          break;
        default:
          break;
      }
      if (qk && down) {
        otherInput = True;
        QApplication::postEvent(tgt, new QKeyEvent(QEvent::KeyPress, qk, (Qt::KeyboardModifiers)mods));
        QApplication::postEvent(tgt, new QKeyEvent(QEvent::KeyRelease, qk, (Qt::KeyboardModifiers)mods));
      }
    };
    // Both pads drive dialogs (pad indices shift as devices come and go).
    // START arrives on sysNav (activate); item-drop B stays on nav.
    XevilGamepadManager::KeySink sysNav = [dialogTarget,
                                           this](int key, Boolean down) {
      if (key == 14 && down) {
        otherInput = True;
        QApplication::postEvent(dialogTarget, new QKeyEvent(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier));
        QApplication::postEvent(dialogTarget, new QKeyEvent(QEvent::KeyRelease, Qt::Key_Return, Qt::NoModifier));
      }
    };
    mgr->poll(nav, nav, sysNav);
    return;
  }


  if (viewports.length() == 0) {
    return;
  }
  Viewport *vp0 = (Viewport *)viewports.get(0);
  Viewport *vp1 =
      (viewports.length() > 1) ? (Viewport *)viewports.get(1) : NULL;

  XevilGamepadManager::KeySink sink0 = [vp0, this](int key, Boolean down) {
    if (down && paused_input(True)) {
      return;  // unpausing swallows the press (keyboard parity)
    }
    vp0->receive_key(key, down);
    if (down) {
      otherInput = True;
    }
  };
  if (vp1) {
    XevilGamepadManager::KeySink sink1 = [vp1, this](int key, Boolean down) {
      if (down && paused_input(True)) {
        return;
      }
      vp1->receive_key(key, down);
      if (down) {
        otherInput = True;
      }
    };
    // START arrives on sysPause (pause toggle), never as item-drop here.
    XevilGamepadManager::KeySink sysPause = [this](int key, Boolean down) {
      if (down && paused_input(True)) {
        return;  // unpausing swallows the press
      }
      if (key == 14 && down) {
        // Still raises otherInput so START on demo/game-over screens
        // starts a game; Game drops the pause half there.
        menu_toggle_pause(True);
        otherInput = True;
      }
    };
    mgr->poll(sink0, sink1, sysPause);
  } else {
    XevilGamepadManager::KeySink sysPause = [this](int key, Boolean down) {
      if (down && paused_input(True)) {
        return;
      }
      if (key == 14 && down) {
        menu_toggle_pause(True);
        otherInput = True;
      }
    };
    mgr->poll(sink0, XevilGamepadManager::KeySink(), sysPause);
  }
}
#endif

// ---------------------------------------------------------------------------
// Menu actions + dialogs.
// ---------------------------------------------------------------------------

void Ui::menu_new_game() { settingsChanges |= UInewGame; }

void Ui::menu_quit() { settingsChanges |= UIquit; }

void Ui::menu_set_humans(int n) {
  settingsChanges |= UIhumansNum;
  settings.humansNum = n;
}

void Ui::menu_set_enemies(int n) {
  settingsChanges |= UIenemiesNum;
  settings.enemiesNum = n;
}

void Ui::menu_toggle_refill(Boolean on) {
  settingsChanges |= UIenemiesRefill;
  settings.enemiesRefill = on;
}

void Ui::menu_toggle_cooperative(Boolean on) {
  settingsChanges |= UIcooperative;
  settings.cooperative = on;
}

void Ui::menu_set_style(GameStyleType t) {
  settingsChanges |= UIstyle;
  settings.style = t;
}

void Ui::menu_set_quanta(int q) {
  settingsChanges |= UIquanta;
  settings.quanta = q;
}

void Ui::menu_toggle_pause(Boolean on) {
  settingsChanges |= UIpause;
  settings.pause = on;
}

void Ui::viewport_closed(int) { settingsChanges |= UIquit; }

void Ui::submit_chat(const QString &text) {
  settings.chatReceiver[0] = '\0';
  strncpy(settings.chatMessage, text.toUtf8().constData(),
          UI_CHAT_MESSAGE_MAX);
  settings.chatMessage[UI_CHAT_MESSAGE_MAX] = '\0';
  settingsChanges |= UIchatRequest;
}

void Ui::show_help() {
  QDialog dlg;
  dlg.setWindowTitle(tr("XEvil Help"));
  QVBoxLayout *layout = new QVBoxLayout(&dlg);
  QTextEdit *view = new QTextEdit(&dlg);
  view->setReadOnly(True);
  view->setFont(xvars.font);
  view->setPlainText(
      tr("XEvil - fast-action kill-everything. Press any key or pad\n"
         "button to jump in; F1 pauses, F11 fullscreen.\n\n"
         "Fire shoots your weapon - or punches, when unarmed.\n\n"
         "Player 1 (right side): arrows or numpad to move, Insert or\n"
         "Enter to fire, Home/PageUp change/drop weapon, Delete/End/PageDown\n"
         "use/change/drop item, Space chat. F1 pauses.\n\n"
         "Player 2 (left side): L/;/./,/M,K,I,O,P move, A fire, S/D weapons,\n"
         "Z/X/C items, F3 chat.\n\n"
         "Gamepad: left stick/d-pad moves, right stick fires in its\n"
         "direction, RT fires (facing). A uses items, X changes items,\n"
         "B drops items, Y/LB change weapons, RB drops weapons,\n"
         "BACK changes items, START pauses, GUIDE chats. Any button\n"
         "starts the game and unpauses. In dialogs: fire/START = OK,\n"
         "B/GUIDE = cancel, A = space, d-pad = arrows, LB/RB = tab.\n\n"
         "Menus (top bar, also mirrored to the desktop global menu):\n"
         "Game (new/quit), Players (humans/enemies/cooperative),\n"
         "Style (Kill/Duel/Extended/Training), Options (pause/speed/\n"
         "fullscreen/controls), Help. The hamburger button opens the\n"
         "same menus in-window.\n\n"
         "Full instructions (incl. network play): "
         "http://www.xevil.com/docs/instructions.html"));
  view->setMinimumSize(64 * xvars.fontSize.width(),
                       20 * xvars.fontSize.height());
  layout->addWidget(view);
  QDialogButtonBox *buttons =
      new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
  layout->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
  dlg.exec();
}

void Ui::show_controls() {
  QDialog dlg;
  dlg.setWindowTitle(tr("Controls"));
  QVBoxLayout *layout = new QVBoxLayout(&dlg);

  QTableWidget *table = new QTableWidget(UI_KEYS_MAX, 3, &dlg);
  table->setHorizontalHeaderLabels(
      QStringList() << tr("Command") << tr("Player 1") << tr("Player 2"));
  table->verticalHeader()->setVisible(False);
  table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table->setSelectionBehavior(QAbstractItemView::SelectRows);

  for (int k = 0; k < UI_KEYS_MAX; k++) {
    QTableWidgetItem *name = new QTableWidgetItem(keysNames[k]);
    name->setFlags(name->flags() & ~Qt::ItemIsSelectable);
    table->setItem(k, 0, name);
    for (int input = 0; input < 2; input++) {
      QStringList parts;
      const QList<QtBinding> &list = keyBindings[input][k];
      for (int i = 0; i < list.size(); i++) {
        parts << QKeySequence(list[i].key).toString();
      }
      QTableWidgetItem *item = new QTableWidgetItem(parts.join(", "));
      table->setItem(k, input + 1, item);
    }
  }
  table->resizeColumnsToContents();
  layout->addWidget(table);

  // Gamepad mapping reference (read-only): the pad is fixed-map,
  // unlike the rebindable keyboard above.
  QLabel *padTitle = new QLabel(tr("Gamepad"), &dlg);
  QFont bold = padTitle->font();
  bold.setBold(True);
  padTitle->setFont(bold);
  layout->addWidget(padTitle);
  static const char *padRows[][2] = {
      {"Left stick / D-pad", "Move"},
      {"Right stick", "Aim + fire"},
      {"RT", "Fire (facing)"},
      {"A", "Use item"},
      {"X", "Change item"},
      {"B", "Drop item"},
      {"Y", "Change weapon"},
      {"LB / RB", "Change / drop weapon"},
      {"LT", "Use item"},
      {"BACK", "Change item"},
      {"START", "Pause"},
      {"GUIDE", "Chat"},
  };
  const int padRowCount = sizeof(padRows) / sizeof(padRows[0]);
  QTableWidget *padTable = new QTableWidget(padRowCount, 2, &dlg);
  padTable->setHorizontalHeaderLabels(
      QStringList() << tr("Pad input") << tr("Action"));
  padTable->verticalHeader()->setVisible(False);
  padTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
  padTable->setSelectionMode(QAbstractItemView::NoSelection);
  for (int r = 0; r < padRowCount; r++) {
    QTableWidgetItem *in = new QTableWidgetItem(tr(padRows[r][0]));
    in->setFlags(in->flags() & ~Qt::ItemIsSelectable);
    padTable->setItem(r, 0, in);
    QTableWidgetItem *act = new QTableWidgetItem(tr(padRows[r][1]));
    act->setFlags(act->flags() & ~Qt::ItemIsSelectable);
    padTable->setItem(r, 1, act);
  }
  padTable->resizeColumnsToContents();
  // Fit without scrolling: show all rows.
  padTable->setMinimumHeight(
      padTable->horizontalHeader()->height() +
      padRowCount * padTable->rowHeight(0));
  padTable->setMaximumHeight(padTable->minimumHeight());
  layout->addWidget(padTable);

  QLabel *hint = new QLabel(
      tr("Select a binding cell, then press a key to rebind. Esc cancels."),
      &dlg);
  layout->addWidget(hint);

  // Key capture: an event filter that grabs the next KeyPress after a
  // binding cell is clicked. No MOC needed (virtual override only).
  class KeyCaptureFilter : public QObject {
  public:
    KeyCaptureFilter(Ui *u, QTableWidget *t, QObject *parent)
        : QObject(parent), ui(u), table(t), active(False) {}

    Boolean isActive() const { return active; }

    void start(int r, int c) {
      row = r;
      input = c - 1;
      oldText = table->item(r, c)->text();
      table->item(r, c)->setText(tr("<press a key>"));
      active = True;
    }

    bool eventFilter(QObject *, QEvent *ev) override {
      if (!active || ev->type() != QEvent::KeyPress) {
        return False;
      }
      QKeyEvent *kev = static_cast<QKeyEvent *>(ev);
      if (kev->key() == Qt::Key_Escape) {
        table->item(row, input + 1)->setText(oldText);
      } else {
        QtBinding b;
        b.key = kev->key();
        b.mods = (unsigned int)(kev->modifiers() & ~Qt::KeypadModifier);
        ui->rebind_key(input, row, b);
        table->item(row, input + 1)
            ->setText(QKeySequence(b.key).toString());
      }
      active = False;
      return True;
    }

  private:
    Ui *ui;
    QTableWidget *table;
    Boolean active;
    int row, input;
    QString oldText;
  };

  KeyCaptureFilter *filter = new KeyCaptureFilter(this, table, &dlg);
  dlg.installEventFilter(filter);
  connect(table, &QTableWidget::cellClicked,
          [filter](int row, int col) {
            if (col > 0 && row >= 0 && row < UI_KEYS_MAX &&
                !filter->isActive()) {
              filter->start(row, col);
            }
          });

  QDialogButtonBox *buttons = new QDialogButtonBox(
      QDialogButtonBox::Close | QDialogButtonBox::RestoreDefaults, &dlg);
  layout->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

  connect(buttons->button(QDialogButtonBox::RestoreDefaults),
          &QPushButton::clicked, [&]() {
            set_keyset(0, UIlinux);
            for (int k = 0; k < UI_KEYS_MAX; k++) {
              for (int input = 0; input < 2; input++) {
                QStringList parts;
                const QList<QtBinding> &list = keyBindings[input][k];
                for (int i = 0; i < list.size(); i++) {
                  parts << QKeySequence(list[i].key).toString();
                }
                table->item(k, input + 1)->setText(parts.join(", "));
              }
            }
          });

  dlg.exec();
}

IViewportInfo *Ui::get_viewport_info() { return Viewport::get_info(); }
