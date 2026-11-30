// Qt Ui: owns viewports, settings, keymaps, dialogs. Replaces x11/ui.h.
// Same Game-facing contract; rendering/input via Qt (native Wayland).

#ifndef QT_UI_H
#define QT_UI_H

#include <QList>
#include <QObject>

class QTimer;

#include "coord.h"
#include "game_style.h"
#include "intel.h"
#include "sound.h"
#include "ui_cmn.h"
#include "viewport.h"

#define UI_VIEWPORTS_MAX 6
#define UI_SHORT_STRING_LENGTH 80

enum UIkeyset {
  UIsun3,
  UIdecmips,
  UIiris,
  UIncd,
  UItektronix,
  UIsun4,
  UIrsaix,
  UIsun4_sparc,
  UImac,
  UIalpha,
  UIlinux,
  UIunspecifiedKeyset
};

class Ui;
typedef Ui *UiP;

// One key binding: Qt::Key + normalized modifiers (keypad bit stripped).
struct QtBinding {
  int key;
  unsigned int mods;
};

// Should move all this into ui_cmn.h
class UIsettings {
public:
#ifdef XEVIL_SDL_AUDIO
  enum SOUNDTRACKTYPE { NONE = 0, CD = 1, WAV = 2, MIDI = 3 };
  SOUNDTRACKTYPE musictype;
#endif
  int humansNum;
  int enemiesNum;
  Boolean enemiesRefill;
  Boolean pause;
  GameStyleType style;
  Quanta quanta;
  Boolean sound;
  Rooms worldRooms;
  int soundvol;
  int trackvol;
  Boolean cooperative;
  char connectHostname[R_NAME_MAX];  // UIconnectServer
  CMN_PORT connectPort;              // UIconnectServer
  char humanName[IT_STRING_LENGTH];  // UIconnectServer, UIrunServer
  CMN_PORT serverPort;               // UIrunServer
  Boolean localHuman;                // UIrunServer
  char chatReceiver[IT_STRING_LENGTH];  // UIchatRequest
  char chatMessage[UI_CHAT_MESSAGE_MAX + 1];  // UIchatRequest
};

class Ui : public QObject,
           public IDifficultyCallback,
           public IStyleInfo,
           public IKeyObserver {
public:
  Ui(int *argc, char **argv, WorldP w, LocatorP l, char **displayNames,
     char *fontName, SoundManager *, const DifficultyLevel dLevels[],
     RoleType);
  /* EFFECTS: Create user interface with one viewport (number 0). */

  ~Ui();

  int get_viewports_num();
  int get_viewports_num_on_dpy(int dpyNum);
  int get_viewport_on_dpy(int dpyNum, int v);
  int get_dpy_num(int viewportNum);
  int get_dpy_max() { return xvars.dpyMax; }

  UImask get_settings(UIsettings &s);
  const char *const *get_keys_names() {
    return (const char *const *)keysNames;
  }
  Boolean settings_changed() { return settingsChanges != UInone; }
  Boolean keyset_set(int dpyNum) { return keysetSet[dpyNum]; }

  void set_humans_num(int);
  void set_enemies_num(int);
  void set_enemies_refill(Boolean);
  void set_style(GameStyleType);
  void set_quanta(Quanta);
  void set_cooperative(Boolean);

  void set_track_volume(int);
  void set_sound_volume(int);
  void set_sound_onoff(Boolean);
#ifdef XEVIL_SDL_AUDIO
  void set_musictype(UIsettings::SOUNDTRACKTYPE t);
#endif
  void set_world_rooms(const Rooms &) {}
  void set_role_type(RoleType r) { roleType = r; }

  void set_humans_playing(int);
  void set_enemies_playing(int);

  void set_level(const char *);

  static void set_reduce_draw(Boolean val) { Viewport::set_reduce_draw(val); }
  static void set_use_buffer(Boolean) {}
  /* NOTE: Qt always double-buffers. */

  Boolean other_input() { return otherInput; }

  void set_input(int vNum, UIinput input);

  void set_keyset(int dpyNum, UIkeyset keyset);
  /* EFFECTS: Install the default Qt key bindings. */

  // Key rebinding.
  void rebind_key(int input, int key, const QtBinding &binding);

  void set_difficulty(int) {}
  void set_pause(Boolean);
  void set_prompt_difficulty();
  void unset_prompt_difficulty();
  int get_difficulty() { return difficulty; }

  // Difficulty-prompt navigation for gamepads (keyboard digits work
  // directly). Selection shown with a ">" marker in the prompt.
  int prompt_selected() const { return promptSelection; }
  void prompt_cycle(int dir);
  void prompt_confirm();
  Boolean prompt_handle(int key, Boolean down);
  /* EFFECTS: Map a gamepad virtual key onto the prompt. Returns True
     (handled, swallow it). */

  virtual void change_difficulty(int);
  virtual GameStyleType get_game_style_type();
  virtual RoleType get_role_type() { return roleType; }

  virtual void key_event(int qtKey, unsigned int qtMods, Boolean down);
  Boolean paused_input(Boolean down);
  Boolean paused_now() const { return pause; }
  /* EFFECTS: Swallow keys while paused (unpauses on any press). */

  int add_viewport();
  void del_viewport();

  void register_intel(int n, IntelP intel);

  void demo_reset();
  void reset();
  void set_redraw_arena();

  void process_event(int dpyNum, CMN_EVENTDATA event);

  void pre_clock();
  void post_clock();

  // Menu actions (called by viewport menus / dialogs).
  void menu_new_game();
  void menu_quit();
  void menu_set_humans(int n);
  void menu_set_enemies(int n);
  void menu_toggle_refill(Boolean on);
  void menu_toggle_cooperative(Boolean on);
  void menu_set_style(GameStyleType t);
  void menu_set_quanta(int q);
  void menu_toggle_pause(Boolean on);
  void show_help();
  void show_controls();
  void submit_chat(const QString &text);
  void viewport_closed(int viewportNum);
  /* EFFECTS: A viewport window was closed; quit like X11 WM_DELETE. */

  static IViewportInfo *get_viewport_info();
  static void set_synchronous() {}
  /* NOTE: No-op on Qt (no async X protocol). */
  static void set_large_viewport(Boolean val) { largeViewport = val; }
  static void set_smooth_scroll(Boolean val) { smoothScroll = val; }

private:
  void set_message(const char *message);
  void init_qt(char *fontName);
  void run_license_dialog(int argc, char **argv);
  void poll_gamepad();

  static char *keysNames[UI_KEYS_MAX];

  char **argv;
  int argc;
  Xvars xvars;
  char **displayNames;
  char *fontName;
  SoundManager *soundManager;
  PtrList viewports;  // List of (Viewport*).

  // Single-display maps (kept for Game compatibility).
  int vIndex[Xvars::DISPLAYS_MAX][UI_VIEWPORTS_MAX];
  int vIndexNum[Xvars::DISPLAYS_MAX];
  int vIndexMax[Xvars::DISPLAYS_MAX];

  WorldP world;
  LocatorP locator;

  // Key bindings: [input][key] -> list of Qt (key, mods).
  QList<QtBinding> keyBindings[2][UI_KEYS_MAX];
  Boolean keysetSet[Xvars::DISPLAYS_MAX];

  UIsettings settings;
  UImask settingsChanges;
  Boolean otherInput;

  Timer messageTimer;
  Boolean pause;

  RoleType roleType;

  int difficulty;
  const DifficultyLevel *difficultyLevels;
  int promptSelection;

#ifdef XEVIL_GAMEPAD
  void *gamepadMgr;
  QTimer *padTimer;
#endif

  static Boolean largeViewport;
  static Boolean smoothScroll;
};

#endif
