// Qt viewport: one game view per top-level window. Replaces
// x11/viewport.h. Rendering is canvas-based (single QWidget painted
// with QPainter); menus are native QMenuBar entries.
//
// Only the Game<->Ui contract and the static ViewportInfo provider are
// shared with cmn; everything else here is Qt-specific.

#ifndef QT_VIEWPORT_H
#define QT_VIEWPORT_H

#include <QWidget>

#include "coord.h"
#include "intel.h"
#include "ui_cmn.h"
#include "world.h"
#include "locator.h"
#include "xdata.h"

class QMouseEvent;
class QCloseEvent;
class QResizeEvent;
class QMenu;
class QVBoxLayout;

struct QtTopMenu {
  const char *label;
  QMenu *menu;
};

// KeyState handles XEvil virtual keys, i.e. 0 <= key < UI_KEYS_MAX
class KeyState : public IKeyState {
public:
  KeyState();

  virtual Boolean key_down(int key, void *) { return isDown[key]; }
  /* EFFECTS: Return whether the given key is currently down. */

  void set(int key, Boolean down) {
    assert(key >= 0 && key < UI_KEYS_MAX);
    isDown[key] = down;
  }
  /* EFFECTS: Set the up/down state of a key. */

private:
  Boolean isDown[UI_KEYS_MAX];
};

// Way of reporting that the user has specified the difficulty level.
class IDifficultyCallback {
public:
  virtual void change_difficulty(int) = 0;
};

// So the Viewport can get the GameStyleType to decide on some of the
// text for the statuses.
class IStyleInfo {
public:
  virtual GameStyleType get_game_style_type() = 0;

  virtual RoleType get_role_type() = 0;
};

// Key routing across viewports: a key event on any viewport can drive
// a different viewport (same as X11).
class IKeyObserver {
public:
  virtual void key_event(int qtKey, unsigned int qtMods, Boolean down) = 0;
  /* EFFECTS: Report that a key was pressed or released. */
};

class Ui;
typedef Ui *UiP;

class Viewport;
class ChatEdit;
class HudWidget;

// Viewport window for one player. Canvas rendering, in-window menus.
// Plain QWidget top level (not QMainWindow): avoids native platform menu
// integration, which crashes on some Qt platform plugins.
class Viewport : public QWidget, public IDispatcher {
public:
  Viewport(Xvars &xvars, WorldP, LocatorP, Boolean largeViewport,
           Boolean smoothScroll, RoleType roleType,
           IDifficultyCallback *diffCB, IStyleInfo *styleInfo,
           IKeyObserver *keyObserver, Ui *ui, int viewportNum,
           const DifficultyLevel difficultyLevels[]);
  /* NOTE: Ui builds the menus after construction via setup_menus(). */

  virtual ~Viewport();

  void setup_menus();
  /* EFFECTS: Build menus: native QMenuBar on real platforms (standard
     dropdowns + global-menu export), button strip where QMenuBar
     crashes (offscreen/minimal). */

  IntelP get_intel() { return intel; }

  void set_menu_humans_num(int);
  void set_menu_enemies_num(int);

  void set_enemies_refill(Boolean);

  void set_style_and_role_type(GameStyleType style, RoleType);
  /* NOTE: Only together for efficiency in updating the sensitivity
     of the menu items. */

  void set_quanta(Quanta);
  void set_cooperative(Boolean);

  void set_humans_playing(int);
  void set_enemies_playing(int);

  void set_level(const char *);

  UIinput get_input() { return input; }
  void set_input(UIinput);
  /* EFFECTS: Specify whether to use the right or left key bindings. */

  void set_message(const char *);
  /* EFFECTS: Set the message in the message bar. */

  void set_arena_message(const char *message, Quanta);
  /* EFFECTS: Display message in the arena area for the given number of
     turns. Makes a copy of the argument. */

  void set_redraw_arena() { redrawArena = True; }

  static void accept_input() { acceptInput = True; }
  /* EFFECTS: No Viewports will accept user input until this is called. */

  void register_intel(int humanColorNum, IntelP intel);
  /* REQUIRES: intel is non-NULL, not registered elsewhere. */

  void clear_all();
  /* EFFECTS: Blank for pause. */
  void unclear_all();
  /* EFFECTS: Force everything to get drawn (unpause). */

  void set_prompt_difficulty(Boolean val);
  void reset();

  virtual void dispatch(ITcommand, void *);
  /* NOTE: For implementing IDispatcher. */

  void receive_key(int key, Boolean);
  /* EFFECTS: Ui tells us when a key for this viewport is pressed. */

  void process_key_event(int qtKey, unsigned int qtMods, Boolean down);
  /* EFFECTS: Route a Qt key event: difficulty prompt, chat field, or
     forward to the IKeyObserver for keymap matching. */

  static IViewportInfo *get_info();
  static void init_viewport_info(Boolean isStretched, Boolean smoothScroll);

  virtual Dim get_inner_dim();
  virtual Dim get_extra_dim();

  void pre_clock();
  void post_clock();

  static Boolean get_reduce_draw() { return reduceDraw; }
  static void set_reduce_draw(Boolean val) { reduceDraw = val; }

  // Viewport geometry in unstretched pixels (mirrors X11 constants).
  enum { SM_COL_MAX = 30, SM_ROW_MAX = 16, SM_EXTRA_COL = 2, SM_EXTRA_ROW = 0 };
  enum { LG_COL_MAX = 26, LG_ROW_MAX = 16, LG_EXTRA_COL = 2, LG_EXTRA_ROW = 0 };

protected:
  void keyPressEvent(QKeyEvent *event) override;
  void keyReleaseEvent(QKeyEvent *event) override;
  void mousePressEvent(QMouseEvent *event) override;
  void closeEvent(QCloseEvent *event) override;
  void resizeEvent(QResizeEvent *event) override;

private:
  class ArenaWidget;
  friend class ArenaWidget;

  void render_arena();
  /* EFFECTS: Re-render the world + objects + ticks + arena message
     into the arena image. */

  QList<QtTopMenu> build_menus();
  void setup_menus_native();
  void setup_menus_fallback();
  void setup_burger_menu();
  /* EFFECTS: Always-visible in-window menu button (the native menubar
     is hidden when a desktop like Hearth shows it globally). */

  void refresh_hud();
  /* EFFECTS: Push status/message strings into the HUD widgets. */

  QRect arena_dest_rect(const QSize &avail) const;
  /* EFFECTS: Arena rect fitted into avail, keeping aspect ratio. */

  void follow_intel();
  void update_statuses();
  void draw_canvas(QPainter &p);
  /* EFFECTS: Paint arena image, statuses, message bar, overlays. */

  Boolean shift_viewport(int cols, int rows);

  Xvars &xvars;
  WorldP world;
  LocatorP locator;
  Ui *ui;
  int viewportNum;

  Boolean largeViewport;
  Boolean smoothScroll;

  // The rectangular box of wsquares that the viewport is showing,
  // unstretched coordinates.
  Area viewportArea;

  IntelP intel;
  int humanColorNum;
  KeyState *keyState;
  KeyDispatcher *keyDispatcher;
  UIinput input;
  Boolean promptDifficulty;

  // Status strings (mirrors the X11 status panels).
  char *stName;
  char *stClass;
  char *stHealth;
  char *stMass;
  char *stWeapon;
  char *stItem;
  char *stLives;
  char *stKills;
  QColor weaponColor;
  char *humansText;
  char *enemiesText;
  char *levelText;
  char *messageText;
  char *arenaMessage;
  Timer arenaMessageTimer;
  Boolean redrawArena;
  Boolean cleared;
  Boolean paused;

  const DifficultyLevel *difficultyLevels;
  RoleType roleType;

  IDifficultyCallback *diffCallback;
  IStyleInfo *styleInfo;
  IKeyObserver *keyObserver;

  // Arena pixel buffer (stretched coordinates).
  QImage arenaImage;
  int arenaWidth;
  int arenaHeight;

  ArenaWidget *arenaWidget;
  ChatEdit *chatEdit;
  HudWidget *hudWidget;
  QVBoxLayout *topLayout;
  Boolean hudDirty;
  QMenu *burgerMenu;
  QAction *burgerPauseAction;

  // Last wall-clock resize, for animation-friendly rendering.
  qint64 lastResizeMs;

  void toggle_fullscreen();
  /* EFFECTS: Toggle between fullscreen and windowed for this viewport. */

  static Boolean acceptInput;
  static Boolean reduceDraw;
};

#endif
