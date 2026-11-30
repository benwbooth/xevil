// Qt Viewport implementation: canvas rendering + toolbar menus + Qt input.
// Mirrors x11/viewport.cpp behavior (follow/scroll, statuses, ticks,
// difficulty prompt, chat dispatch) without Xlib.

#include "viewport.h"
#include "ui.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QFontMetrics>
#include <QGridLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <cstdio>

#include <functional>
#include <strstream>

#include "physical.h"
#include "role.h"

using namespace std;

// ChatEdit: QLineEdit that reports Escape via callback (no MOC needed).

// ChatEdit: QLineEdit that reports Escape via callback (no MOC needed).
class ChatEdit : public QLineEdit {
public:
  explicit ChatEdit(QWidget *parent = nullptr) : QLineEdit(parent) {}
  std::function<void()> onEscape;

protected:
  void keyPressEvent(QKeyEvent *event) override {
    if (event->key() == Qt::Key_Escape) {
      if (onEscape) {
        onEscape();
      }
      return;
    }
    QLineEdit::keyPressEvent(event);
  }
};

// HudWidget: native status/message widgets below the arena (desktop
// theme applies automatically). Mirrors the X11 status panels.
class HudWidget : public QWidget {
public:
  explicit HudWidget(QWidget *parent = nullptr) : QWidget(parent) {
    QGridLayout *g = new QGridLayout(this);
    g->setContentsMargins(6, 2, 6, 2);
    g->setHorizontalSpacing(12);
    g->setVerticalSpacing(0);
    int r = 0;
    name = new QLabel(this);
    klass = new QLabel(this);
    g->addWidget(name, r, 0);
    g->addWidget(klass, r, 1);
    r++;
    health = new QLabel(this);
    mass = new QLabel(this);
    g->addWidget(health, r, 0);
    g->addWidget(mass, r, 1);
    r++;
    weapon = new QLabel(this);
    item = new QLabel(this);
    g->addWidget(weapon, r, 0);
    g->addWidget(item, r, 1);
    r++;
    lives = new QLabel(this);
    kills = new QLabel(this);
    g->addWidget(lives, r, 0);
    g->addWidget(kills, r, 1);
    r++;
    humans = new QLabel(this);
    enemies = new QLabel(this);
    g->addWidget(humans, r, 0);
    g->addWidget(enemies, r, 1);
    r++;
    level = new QLabel(this);
    level->setWordWrap(True);
    g->addWidget(level, r, 0, 1, 2);
    r++;
    msg1 = new QLabel(this);
    msg1->setWordWrap(True);
    g->addWidget(msg1, r, 0, 1, 2);
    r++;
    msg2 = new QLabel(this);
    msg2->setWordWrap(True);
    g->addWidget(msg2, r, 0, 1, 2);
    g->setColumnStretch(0, 1);
    g->setColumnStretch(1, 1);
  }

  QLabel *name, *klass, *health, *mass;
  QLabel *weapon, *item, *lives, *kills;
  QLabel *humans, *enemies, *level, *msg1, *msg2;
};

// ArenaWidget: thin paint shell around Viewport::draw_canvas.
// (Defined early: the Viewport constructor sizes it.)
class Viewport::ArenaWidget : public QWidget {
public:
  explicit ArenaWidget(Viewport *v) : QWidget(v), vp(v) {}

  QSize sizeHint() const override {
    // Ideal size: arena 1:1 (HUD sizes itself from its layout).
    return QSize(vp->arenaWidth, vp->arenaHeight);
  }

protected:
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    vp->draw_canvas(p);
  }

private:
  Viewport *vp;
};

KeyState::KeyState() {
  for (int n = 0; n < UI_KEYS_MAX; n++) {
    isDown[n] = False;
  }
}

Boolean Viewport::acceptInput = False;
Boolean Viewport::reduceDraw = False;

// Scroll steps for keyboard scrolling without an intel (X11 parity).
#define ROW_SHIFT 5
#define COL_SHIFT 4

// Arena border flash time for ticks (X11 DiscreteScroller behavior is
// folded into the smooth renderer; ticks always draw).
class ArenaWidget;

// ---------------------------------------------------------------------------
// Viewport
// ---------------------------------------------------------------------------

Viewport::Viewport(Xvars &xv, WorldP w, LocatorP l, Boolean large,
                   Boolean smooth, RoleType rType,
                   IDifficultyCallback *diffCB, IStyleInfo *styleInfo,
                   IKeyObserver *keyObserver, Ui *u, int vNum,
                   const DifficultyLevel dLevels[])
    : xvars(xv),
      world(w),
      locator(l),
      ui(u),
      viewportNum(vNum),
      largeViewport(large),
      smoothScroll(smooth),
      intel(NULL),
      humanColorNum(0),
      input(UI_INPUT_NONE),
      promptDifficulty(False),
      stName(Utils::strdup("")),
      stClass(Utils::strdup("")),
      stHealth(Utils::strdup("")),
      stMass(Utils::strdup("")),
      stWeapon(Utils::strdup("")),
      stItem(Utils::strdup("")),
      stLives(Utils::strdup("")),
      stKills(Utils::strdup("")),
      weaponColor(xv.white),
      humansText(Utils::strdup("")),
      enemiesText(Utils::strdup("")),
      levelText(Utils::strdup("")),
      messageText(Utils::strdup("")),
      arenaMessage(NULL),
      redrawArena(True),
      cleared(False),
      paused(False),
      difficultyLevels(dLevels),
      roleType(rType),
      diffCallback(diffCB),
      styleInfo(styleInfo),
      keyObserver(keyObserver),
      burgerMenu(NULL),
      burgerPauseAction(NULL),
      lastResizeMs(0) {
  keyState = new KeyState();
  keyDispatcher = new KeyDispatcher();
  assert(keyState && keyDispatcher);

  arenaMessageTimer.set_max(UI_ARENA_MESSAGE_TIME);
  arenaMessageTimer.set();

  // Viewport area in unstretched pixels.
  Dim inner = get_inner_dim();
  Dim extra = get_extra_dim();
  Dim total(inner.rowMax + 2 * extra.rowMax, inner.colMax + 2 * extra.colMax);
  Size totalPx;
  totalPx.set(total.colMax * WSQUARE_WIDTH, total.rowMax * WSQUARE_HEIGHT);
  Area area(Pos(0, 0), totalPx);
  viewportArea = area;

  arenaWidth = xvars.stretch_x(area.get_size().width);
  arenaHeight = xvars.stretch_x(area.get_size().height);
  arenaImage = QImage(arenaWidth, arenaHeight, QImage::Format_RGB32);
  arenaImage.fill(Qt::black);

  arenaWidget = new ArenaWidget(this);
  arenaWidget->setMinimumSize(320, 200);
  arenaWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  hudWidget = new HudWidget(this);
  hudWidget->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
  hudWidget->setStyleSheet("background-color: black;");
  hudDirty = True;

  chatEdit = new ChatEdit(this);
  chatEdit->hide();
  connect(chatEdit, &QLineEdit::returnPressed, [this]() {
    ui->submit_chat(chatEdit->text());
    chatEdit->clear();
    chatEdit->hide();
    this->setFocus();
  });
  chatEdit->onEscape = [this]() {
    chatEdit->clear();
    chatEdit->hide();
    this->setFocus();
  };

  QVBoxLayout *layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(arenaWidget, /*stretch=*/1);
  layout->addWidget(hudWidget, /*stretch=*/0);
  layout->addWidget(chatEdit);
  topLayout = layout;
  setFocusPolicy(Qt::StrongFocus);
  arenaWidget->setFocusPolicy(Qt::NoFocus);

  const char *title = "XEvil";
  if (roleType == R_CLIENT) {
    title = "XEvil [Client]";
  } else if (roleType == R_SERVER) {
    title = "XEvil [Server]";
  }
  setWindowTitle(title);
}

Viewport::~Viewport() {
  delete keyDispatcher;
  delete keyState;
  Utils::freeif(stName);
  Utils::freeif(stClass);
  Utils::freeif(stHealth);
  Utils::freeif(stMass);
  Utils::freeif(stWeapon);
  Utils::freeif(stItem);
  Utils::freeif(stLives);
  Utils::freeif(stKills);
  Utils::freeif(humansText);
  Utils::freeif(enemiesText);
  Utils::freeif(levelText);
  Utils::freeif(messageText);
  Utils::freeif(arenaMessage);
}

Dim Viewport::get_inner_dim() {
  if (largeViewport) {
    Dim ret(LG_ROW_MAX, LG_COL_MAX);
    return ret;
  }
  Dim ret(SM_ROW_MAX, SM_COL_MAX);
  return ret;
}

Dim Viewport::get_extra_dim() {
  if (largeViewport) {
    Dim ret(LG_EXTRA_ROW, LG_EXTRA_COL);
    return ret;
  }
  Dim ret(SM_EXTRA_ROW, SM_EXTRA_COL);
  return ret;
}

// ---------------------------------------------------------------------------
// Static ViewportInfo provider (used by Role before any Ui exists).
// ---------------------------------------------------------------------------

class QtVInfoProvider : public IViewportInfo {
public:
  void set_viewport_info(const ViewportInfo &v) { info = v; }
  virtual ViewportInfo get_info() { return info; }

private:
  ViewportInfo info;
};

static QtVInfoProvider vInfoProvider;

IViewportInfo *Viewport::get_info() { return &vInfoProvider; }

void Viewport::init_viewport_info(Boolean isStretched, Boolean smoothScroll) {
  ViewportInfo info;
  if (isStretched) {
    if (smoothScroll) {
      Size visible;
      visible.set((LG_COL_MAX + 2 * LG_EXTRA_COL) * WSQUARE_WIDTH,
                  (LG_ROW_MAX + 2 * LG_EXTRA_ROW) * WSQUARE_WIDTH);
      ViewportInfo ret(IT_VISION_RANGE, visible);
      info = ret;
    } else {
      Size logical;
      logical.set(LG_COL_MAX * WSQUARE_WIDTH, LG_ROW_MAX * WSQUARE_HEIGHT);
      Size extra;
      extra.set(LG_EXTRA_COL * WSQUARE_WIDTH, LG_EXTRA_ROW * WSQUARE_HEIGHT);
      ViewportInfo ret(IT_VISION_RANGE, logical, extra);
      info = ret;
    }
  } else {
    if (smoothScroll) {
      Size visible;
      visible.set((SM_COL_MAX + 2 * SM_EXTRA_COL) * WSQUARE_WIDTH,
                  (SM_ROW_MAX + 2 * SM_EXTRA_ROW) * WSQUARE_WIDTH);
      ViewportInfo ret(IT_VISION_RANGE, visible);
      info = ret;
    } else {
      Size logical;
      logical.set(SM_COL_MAX * WSQUARE_WIDTH, SM_ROW_MAX * WSQUARE_HEIGHT);
      Size extra;
      extra.set(SM_EXTRA_COL * WSQUARE_WIDTH, SM_EXTRA_ROW * WSQUARE_HEIGHT);
      ViewportInfo ret(IT_VISION_RANGE, logical, extra);
      info = ret;
    }
  }
  vInfoProvider.set_viewport_info(info);
}

// ---------------------------------------------------------------------------
// Menus (button strip + popups; sets the same UImask bits as X11).
// ---------------------------------------------------------------------------

void Viewport::toggle_fullscreen() {
  if (isFullScreen()) {
    showNormal();
  } else {
    showFullScreen();
  }
}

QList<QtTopMenu> Viewport::build_menus() {
  QList<QtTopMenu> tops;
  QMenu *gameMenu = new QMenu(tr("&Game"), this);
  QAction *newGame = gameMenu->addAction(tr("&New Game"));
  connect(newGame, &QAction::triggered, [this]() { ui->menu_new_game(); });
  QAction *quit = gameMenu->addAction(tr("&Quit"));
  connect(quit, &QAction::triggered, [this]() { ui->menu_quit(); });
  tops.append({QT_TR_NOOP("&Game"), gameMenu});

  QMenu *playersMenu = new QMenu(tr("&Players"), this);
  QMenu *humansMenu = playersMenu->addMenu(tr("&Humans"));
  for (int n = 1; n <= 4; n++) {
    QAction *a = humansMenu->addAction(QString::number(n));
    connect(a, &QAction::triggered, [this, n]() { ui->menu_set_humans(n); });
  }
  QMenu *enemiesMenu = playersMenu->addMenu(tr("&Enemies"));
  const int enemyChoices[] = {0, 1, 2, 4, 8};
  for (unsigned i = 0; i < sizeof(enemyChoices) / sizeof(enemyChoices[0]);
       i++) {
    int n = enemyChoices[i];
    QAction *a = enemiesMenu->addAction(QString::number(n));
    connect(a, &QAction::triggered, [this, n]() { ui->menu_set_enemies(n); });
  }
  QAction *refill = playersMenu->addAction(tr("Enemies &refill"));
  refill->setCheckable(True);
  connect(refill, &QAction::triggered, [this, refill]() {
    ui->menu_toggle_refill(refill->isChecked());
  });
  QAction *coop = playersMenu->addAction(tr("&Cooperative"));
  coop->setCheckable(True);
  connect(coop, &QAction::triggered, [this, coop]() {
    ui->menu_toggle_cooperative(coop->isChecked());
  });
  tops.append({QT_TR_NOOP("&Players"), playersMenu});

  QMenu *styleMenu = new QMenu(tr("&Style"), this);
  struct StyleChoice {
    const char *label;
    GameStyleType type;
  };
  static const StyleChoice styles[] = {
      {"Kill", KILL},
      {"Duel", DUEL},
      {"Extended", EXTENDED},
      {"Training", TRAINING},
  };
  for (unsigned i = 0; i < sizeof(styles) / sizeof(styles[0]); i++) {
    QAction *a = styleMenu->addAction(tr(styles[i].label));
    connect(a, &QAction::triggered, [this, i]() {
      ui->menu_set_style(styles[i].type);
    });
  }
  tops.append({QT_TR_NOOP("&Style"), styleMenu});

  QMenu *optionsMenu = new QMenu(tr("&Options"), this);
  QAction *pause = optionsMenu->addAction(tr("&Pause"));
  pause->setCheckable(True);
  connect(pause, &QAction::triggered, [this, pause]() {
    ui->menu_toggle_pause(pause->isChecked());
  });
  QAction *fullscreen = optionsMenu->addAction(tr("&Fullscreen"));
  fullscreen->setShortcut(QKeySequence(Qt::Key_F11));
  connect(fullscreen, &QAction::triggered, [this]() {
    toggle_fullscreen();
  });
  QMenu *quantaMenu = optionsMenu->addMenu(tr("&Speed"));
  const int quantaChoices[] = {20, 35, 50, 100};
  for (unsigned i = 0; i < sizeof(quantaChoices) / sizeof(quantaChoices[0]);
       i++) {
    int q = quantaChoices[i];
    QAction *a = quantaMenu->addAction(tr("%1 ms").arg(q));
    connect(a, &QAction::triggered, [this, q]() { ui->menu_set_quanta(q); });
  }
  QAction *learn = optionsMenu->addAction(tr("&Controls..."));
  connect(learn, &QAction::triggered, [this]() { ui->show_controls(); });
  tops.append({QT_TR_NOOP("&Options"), optionsMenu});

  QMenu *helpMenu = new QMenu(tr("&Help"), this);
  QAction *help = helpMenu->addAction(tr("&Help..."));
  connect(help, &QAction::triggered, [this]() { ui->show_help(); });
  tops.append({QT_TR_NOOP("&Help"), helpMenu});
  return tops;
}

void Viewport::setup_burger_menu() {
  // Always-visible in-window menu: the native QMenuBar is hidden by
  // desktops that show it globally (e.g. Hearth), so the window would
  // otherwise have no menu at all.
  burgerMenu = new QMenu(this);
  QAction *newGame = burgerMenu->addAction(tr("&New Game"));
  connect(newGame, &QAction::triggered, [this]() { ui->menu_new_game(); });
  burgerPauseAction = burgerMenu->addAction(tr("&Pause"));
  connect(burgerPauseAction, &QAction::triggered, [this]() {
    ui->menu_toggle_pause(!ui->paused_now());
  });
  QMenu *styleMenu = burgerMenu->addMenu(tr("&Style"));
  struct StyleChoice {
    const char *label;
    GameStyleType type;
  };
  static const StyleChoice styles[] = {
      {"Kill", KILL}, {"Duel", DUEL}, {"Extended", EXTENDED}, {"Training", TRAINING},
  };
  for (unsigned i = 0; i < sizeof(styles) / sizeof(styles[0]); i++) {
    QAction *a = styleMenu->addAction(tr(styles[i].label));
    connect(a, &QAction::triggered, [this, i]() {
      ui->menu_set_style(styles[i].type);
    });
  }
  QAction *controls = burgerMenu->addAction(tr("&Controls..."));
  connect(controls, &QAction::triggered, [this]() { ui->show_controls(); });
  QAction *help = burgerMenu->addAction(tr("&Help..."));
  connect(help, &QAction::triggered, [this]() { ui->show_help(); });
  QAction *quit = burgerMenu->addAction(tr("&Quit"));
  connect(quit, &QAction::triggered, [this]() { ui->menu_quit(); });
  connect(burgerMenu, &QMenu::aboutToShow, [this]() {
    burgerPauseAction->setText(ui->paused_now() ? tr("&Resume") : tr("&Pause"));
  });

  QToolBar *burgerBar = new QToolBar(this);
  burgerBar->setMovable(False);
  burgerBar->setFloatable(False);
  topLayout->insertWidget(0, burgerBar);
  QToolButton *b = new QToolButton(burgerBar);
  b->setText(QString::fromUtf8("\u2630 Menu"));
  b->setPopupMode(QToolButton::InstantPopup);
  b->setMenu(burgerMenu);
  b->setFocusPolicy(Qt::NoFocus);
  burgerBar->addWidget(b);
}

void Viewport::setup_menus() {
  // Real menubar on real platforms: standard dropdown behavior and
  // global-menu export (Hearth/arbor read the KDE appmenu protocol).
  // Button strip fallback where QMenuBar crashes (offscreen/minimal,
  // used for headless testing).
  QString platform = QApplication::platformName();
  if (platform == "offscreen" || platform == "minimal") {
    setup_menus_fallback();
  } else {
    setup_menus_native();
  }
  setup_burger_menu();
}

void Viewport::setup_menus_native() {
  QMenuBar *bar = new QMenuBar(this);
  topLayout->insertWidget(0, bar);
  QList<QtTopMenu> tops = build_menus();
  for (int i = 0; i < tops.size(); i++) {
    bar->addMenu(tops[i].menu);
  }
}

void Viewport::setup_menus_fallback() {
  QToolBar *bar = new QToolBar(this);
  bar->setMovable(False);
  bar->setFloatable(False);
  topLayout->insertWidget(0, bar);
  QList<QtTopMenu> tops = build_menus();
  for (int i = 0; i < tops.size(); i++) {
    QAction *a = bar->addAction(tr(tops[i].label));
    a->setMenu(tops[i].menu);
    if (QToolButton *b = qobject_cast<QToolButton *>(bar->widgetForAction(a))) {
      b->setPopupMode(QToolButton::InstantPopup);
      b->setFocusPolicy(Qt::NoFocus);
    }
  }
}
void Viewport::set_menu_humans_num(int) {}
void Viewport::set_menu_enemies_num(int) {}

void Viewport::set_enemies_refill(Boolean) {}

void Viewport::set_style_and_role_type(GameStyleType, RoleType) {}

void Viewport::set_quanta(Quanta) {}

void Viewport::set_cooperative(Boolean) {}

void Viewport::set_humans_playing(int val) {
  Utils::freeif(humansText);
  ostrstream msg;
  if (val == 1) {
    msg << "1 Human" << ends;
  } else {
    msg << val << " Humans" << ends;
  }
  humansText = Utils::strdup(msg.str());
  delete msg.str();
  hudDirty = True;
}

void Viewport::set_enemies_playing(int val) {
  Utils::freeif(enemiesText);
  ostrstream msg;
  if (val == 1) {
    msg << "1 Enemy" << ends;
  } else {
    msg << val << " Enemies" << ends;
  }
  enemiesText = Utils::strdup(msg.str());
  delete msg.str();
  hudDirty = True;
}


void Viewport::set_level(const char *val) {
  Utils::freeif(levelText);
  levelText = Utils::strdup(val ? val : "");
  hudDirty = True;
}

void Viewport::set_input(UIinput inpt) {
  assert(inpt != UI_INPUT_NONE);
  input = inpt;
}

void Viewport::set_message(const char *message) {
  Utils::freeif(messageText);
  messageText = Utils::strdup(message ? message : "");
  hudDirty = True;
}

void Viewport::set_arena_message(const char *msg, Quanta time) {
  Utils::freeif(arenaMessage);
  arenaMessage = Utils::strdup(msg ? msg : "");
  arenaMessageTimer.set(time);
  redrawArena = True;
}

void Viewport::register_intel(int humanColorNum, IntelP intl) {
  assert(intl);
  intel = intl;
  this->humanColorNum = humanColorNum;
}

void Viewport::clear_all() { cleared = True; }

void Viewport::unclear_all() {
  cleared = False;
  redrawArena = True;
}

void Viewport::set_prompt_difficulty(Boolean val) {
  promptDifficulty = val;
  redrawArena = True;
}

void Viewport::reset() {
  intel = NULL;
  redrawArena = True;
  promptDifficulty = False;
  Utils::freeif(arenaMessage);
  arenaMessage = NULL;
  Utils::freeif(messageText);
  messageText = Utils::strdup("");

  Pos zeroPos;
  viewportArea.set_pos(zeroPos);
}

// ---------------------------------------------------------------------------
// Input.
// ---------------------------------------------------------------------------

void Viewport::receive_key(int key, Boolean down) {
  if (promptDifficulty) {
    ui->prompt_handle(key, down);
    return;
  }
  keyState->set(key, down);
}

void Viewport::process_key_event(int qtKey, unsigned int qtMods,
                                 Boolean down) {
  if (chatEdit->isVisible()) {
    return;  // Chat field consumes keys.
  }
  if (qtKey == Qt::Key_F1) {
    fprintf(stderr, "xevil: viewport got F1 down=%d\n", (int)down);
  }
  if (qtKey == Qt::Key_F11 && down) {
    toggle_fullscreen();
    return;
  }
  if ((qtMods & Qt::AltModifier) && qtKey == Qt::Key_Return && down) {
    toggle_fullscreen();
    return;
  }
  if (ui->paused_input(down)) {
    return;  // Any press while paused unpauses (X11 parity).
  }
  if (promptDifficulty) {
    if (!down) {
      return;
    }
    if (qtKey == Qt::Key_0) {
      diffCallback->change_difficulty(0);
    } else if (qtKey == Qt::Key_1) {
      diffCallback->change_difficulty(1);
    } else if (qtKey == Qt::Key_2) {
      diffCallback->change_difficulty(2);
    } else if (qtKey == Qt::Key_3) {
      diffCallback->change_difficulty(3);
    } else if (qtKey == Qt::Key_Up || qtKey == Qt::Key_Left) {
      ui->prompt_cycle(-1);
    } else if (qtKey == Qt::Key_Down || qtKey == Qt::Key_Right) {
      ui->prompt_cycle(1);
    } else if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter ||
               qtKey == Qt::Key_Space) {
      ui->prompt_confirm();
    }
    return;
  }
  keyObserver->key_event(qtKey, qtMods, down);
}

void Viewport::keyPressEvent(QKeyEvent *event) {
  // Ignore auto-repeat: KeyState is level-triggered so repeats carry no
  // new information, and they would toggle pause on->off instantly.
  if (event->isAutoRepeat()) {
    return;
  }
  process_key_event(event->key(), (unsigned int)event->modifiers(), True);
}

void Viewport::keyReleaseEvent(QKeyEvent *event) {
  // Auto-repeat releases carry no new information; X11 never sent them.
  if (event->isAutoRepeat()) {
    return;
  }
  process_key_event(event->key(), (unsigned int)event->modifiers(), False);
}

void Viewport::mousePressEvent(QMouseEvent *) {
  if (promptDifficulty) {
    diffCallback->change_difficulty(DIFF_NORMAL);
  }
}

void Viewport::closeEvent(QCloseEvent *event) {
  ui->viewport_closed(viewportNum);
  event->accept();
}

void Viewport::resizeEvent(QResizeEvent *event) {
  // Timestamp only: pre_clock() keeps repainting (cheap image scale)
  // but skips the full world re-render while resizes stream in, so WM
  // animations (maximize etc.) aren't starved by software rendering.
  lastResizeMs = QDateTime::currentMSecsSinceEpoch();
  QWidget::resizeEvent(event);
}

// Take appropriate action in response to an ITcommand.
void Viewport::dispatch(ITcommand command, void *) {
  if (!acceptInput) {
    return;
  }

  // Can chat even if no associated human. For Server in observer mode.
  if (command == IT_CHAT) {
    // Only enable Chat mode if the current Role supports it.
    if (Role::uses_chat(styleInfo->get_role_type())) {
      chatEdit->show();
      chatEdit->setFocus();
    }
    return;
  }

  // If there is an intel associated with the viewport, give command to it.
  if (intel && intel->is_playing()) {
    // Only give the command to a human.
    if (intel->is_human()) {
      ((HumanP)intel)->set_command(command);
    }
    return;
  }

  // No associated intel, so scroll with the keyset.
  Boolean changed;
  switch (command) {
  case IT_R:
    changed = shift_viewport(COL_SHIFT, 0);
    break;
  case IT_DN_R:
    changed = shift_viewport(COL_SHIFT, ROW_SHIFT);
    break;
  case IT_DN:
    changed = shift_viewport(0, ROW_SHIFT);
    break;
  case IT_DN_L:
    changed = shift_viewport(-COL_SHIFT, ROW_SHIFT);
    break;
  case IT_L:
    changed = shift_viewport(-COL_SHIFT, 0);
    break;
  case IT_UP_L:
    changed = shift_viewport(-COL_SHIFT, -ROW_SHIFT);
    break;
  case IT_UP:
    changed = shift_viewport(0, -ROW_SHIFT);
    break;
  case IT_UP_R:
    changed = shift_viewport(COL_SHIFT, -ROW_SHIFT);
    break;
  default:
    changed = False;
  }

  if (changed) {
    redrawArena = True;
  }
}

Boolean Viewport::shift_viewport(int cols, int rows) {
  Pos shift(cols * WSQUARE_WIDTH, rows * WSQUARE_HEIGHT);

  const Dim worldDim = world->get_dim();

  Pos pos = viewportArea.get_pos();
  Size size = viewportArea.get_size();
  if (shift.x > 0) {
    if (pos.x + shift.x < worldDim.colMax * WSQUARE_WIDTH) {
      pos.x += shift.x;
    }
  }
  if (shift.x < 0) {
    if (pos.x + size.width + shift.x > 0) {
      pos.x += shift.x;
    }
  }
  if (shift.y > 0) {
    if (pos.y + shift.y < worldDim.rowMax * WSQUARE_HEIGHT) {
      pos.y += shift.y;
    }
  }
  if (shift.y < 0) {
    if (pos.y + size.height + shift.y > 0) {
      pos.y += shift.y;
    }
  }

  // See if we actually changed pos.
  if (!(pos == viewportArea.get_pos())) {
    viewportArea.set_pos(pos);
    return True;
  }

  return False;
}

// ---------------------------------------------------------------------------
// Per-turn logic.
// ---------------------------------------------------------------------------

void Viewport::update_statuses() {
  // See if we actually need to do anything.
  if (!intel || !intel->intel_status_changed()) {
    return;
  }

  const IntelStatus *status = intel->get_intel_status();
  hudDirty = True;

  Utils::freeif(stName);
  stName = Utils::strdup(status->name);
  Utils::freeif(stClass);
  stClass = Utils::strdup(status->className);

  Utils::freeif(stHealth);
  {
    ostrstream s;
    if (status->health == -1) {
      s << "Dead" << ends;
    } else {
      s << status->health << " Health" << ends;
    }
    stHealth = Utils::strdup(s.str());
    delete s.str();
  }

  Utils::freeif(stMass);
  {
    ostrstream s;
    s << status->mass << " Mass" << ends;
    stMass = Utils::strdup(s.str());
    delete s.str();
  }

  Utils::freeif(stWeapon);
  {
    ostrstream s;
    if (status->weaponClassId == A_None) {
      s << "No Weapon";
    } else {
      s << status->weapon;
    }
    if (status->ammo != PH_AMMO_UNLIMITED) {
      s << " (" << status->ammo << ")";
    }
    s << ends;
    stWeapon = Utils::strdup(s.str());
    delete s.str();
  }
  weaponColor =
      status->weaponReady ? xvars.green : xvars.red;

  Utils::freeif(stItem);
  {
    ostrstream s;
    if (status->itemClassId == A_None) {
      s << "No Item";
    } else {
      s << status->item << " (" << status->itemCount << ")";
    }
    s << ends;
    stItem = Utils::strdup(s.str());
    delete s.str();
  }

  Utils::freeif(stLives);
  {
    ostrstream s;
    if (styleInfo->get_game_style_type() == EXTENDED) {
      s << (status->humanKills - status->soups) << " Human Kills" << ends;
    } else {
      if (status->lives == IT_INFINITE_LIVES) {
        s << "Unlimited Lives" << ends;
      } else if (status->lives == 1) {
        s << "1 Life" << ends;
      } else {
        s << status->lives << " Lives" << ends;
      }
    }
    stLives = Utils::strdup(s.str());
    delete s.str();
  }

  Utils::freeif(stKills);
  {
    ostrstream s;
    if (styleInfo->get_game_style_type() == EXTENDED) {
      s << status->enemyKills << " Machine Kills" << ends;
    } else {
      int kills = status->humanKills + status->enemyKills;
      if (kills == 1) {
        s << "1 Kill" << ends;
      } else {
        s << kills << " Kills" << ends;
      }
    }
    stKills = Utils::strdup(s.str());
    delete s.str();
  }
}

void Viewport::refresh_hud() {
  const QColor hudWhite(255, 255, 255);
  const QColor hudReady(61, 255, 110);
  const QColor hudDim(150, 150, 150);
  auto setLabel = [&](QLabel *w, const QString &text, const QColor &fg) {
    QPalette pal = w->palette();
    pal.setColor(QPalette::WindowText, fg);
    w->setPalette(pal);
    w->setText(text);
  };
  setLabel(hudWidget->name, QString::fromUtf8(stName), hudWhite);
  setLabel(hudWidget->klass, QString::fromUtf8(stClass), hudWhite);
  setLabel(hudWidget->health, QString::fromUtf8(stHealth), hudWhite);
  setLabel(hudWidget->mass, QString::fromUtf8(stMass), hudWhite);
  setLabel(hudWidget->weapon, QString::fromUtf8(stWeapon),
           weaponColor == xvars.green ? hudReady : hudDim);
  setLabel(hudWidget->item, QString::fromUtf8(stItem), hudWhite);
  setLabel(hudWidget->lives, QString::fromUtf8(stLives), hudWhite);
  setLabel(hudWidget->kills, QString::fromUtf8(stKills), hudWhite);
  setLabel(hudWidget->humans, QString::fromUtf8(humansText), hudWhite);
  setLabel(hudWidget->enemies, QString::fromUtf8(enemiesText), hudWhite);
  setLabel(hudWidget->level, QString::fromUtf8(levelText), hudWhite);
  QStringList lines =
      QString::fromUtf8(messageText ? messageText : "").split(QLatin1Char('\n'));
  setLabel(hudWidget->msg1, lines.value(0), hudWhite);
  setLabel(hudWidget->msg2, lines.value(1), hudWhite);
}

void Viewport::follow_intel() {
  if (intel) {
    // Only follow if playing.
    if (intel->is_playing()) {
      PhysicalP p;
      if ((p = locator->lookup(intel->get_id()))) {
        const Area &a = p->get_area();
        Pos newPos;
        if (smoothScroll) {
          Size vSize = viewportArea.get_size();
          Size half;
          half.set(vSize.width / 2, vSize.height / 2);
          newPos = a.get_middle() - half;
        } else {
          // Page scroll like the X11 discrete scroller.
          Loc l;
          l.set(a.get_middle().y / WSQUARE_HEIGHT,
                a.get_middle().x / WSQUARE_WIDTH);
          Dim inner = get_inner_dim();
          Dim extra = get_extra_dim();
          Loc vLoc;
          vLoc.r = inner.rowMax * (l.r / inner.rowMax) - extra.rowMax;
          vLoc.c = inner.colMax * (l.c / inner.colMax) - extra.colMax;
          Pos vLocPos(vLoc.c * WSQUARE_WIDTH, vLoc.r * WSQUARE_HEIGHT);
          newPos = vLocPos;
        }
        if (!(newPos == viewportArea.get_pos())) {
          viewportArea.set_pos(newPos);
          redrawArena = True;
        }
      }
    }
  }
}

void Viewport::pre_clock() {
  // Before check for death in follow_intel().
  update_statuses();

  follow_intel();

  render_arena();
  if (hudDirty) {
    refresh_hud();
    hudDirty = False;
  }

  arenaMessageTimer.clock();

  // Clear arenaMessage being displayed if time is up.
  if (arenaMessage && arenaMessageTimer.ready()) {
    Utils::freeif(arenaMessage);
    arenaMessage = NULL;
    // Clean up the message next time.
    redrawArena = True;
  }

  arenaWidget->update();
}

void Viewport::post_clock() {
  // Want this immediately after the events have been pulled from the
  // queue and before Locator::clock().
  if (input != UI_INPUT_NONE) {
    keyDispatcher->clock(keyState, this, NULL);
  }
}

// ---------------------------------------------------------------------------
// Rendering.
// ---------------------------------------------------------------------------

void Viewport::render_arena() {
  if (promptDifficulty || cleared || paused) {
    return;  // Overlay/text painted by draw_canvas instead.
  }

  // While the WM animates (maximize, snap, ...), resizes stream in at
  // display rate. Skip the expensive full world re-render and let
  // draw_canvas() scale the cached image; the fresh frame lands once
  // resizes settle (redrawArena stays set).
  if (!arenaImage.isNull() && lastResizeMs &&
      QDateTime::currentMSecsSinceEpoch() - lastResizeMs < 250) {
    return;
  }

  if (arenaImage.isNull()) {
    arenaImage = QImage(arenaWidth, arenaHeight, QImage::Format_RGB32);
  }

  // Full redraw every turn (smooth path): world, objects, ticks.
  Boolean reduceDraw = Viewport::get_reduce_draw();
  world->draw(&arenaImage, xvars, 0, viewportArea, reduceDraw, smoothScroll);
  locator->draw_directly(&arenaImage, xvars, 0, viewportArea);

  if (intel) {
    locator->draw_ticks(&arenaImage, xvars, 0, viewportArea, intel->get_id(),
                        locator);
  }

  redrawArena = False;
}

QRect Viewport::arena_dest_rect(const QSize &avail) const {
  // Fit the arena into the canvas, keeping aspect ratio.
  int w = avail.width();
  int h = avail.height();
  if (w < 1) {
    w = 1;
  }
  if (h < 1) {
    h = 1;
  }
  QSize fitted = QSize(arenaWidth, arenaHeight).scaled(QSize(w, h),
                                                       Qt::KeepAspectRatio);
  int x = (avail.width() - fitted.width()) / 2;
  if (x < 0) {
    x = 0;
  }
  return QRect(x, 0, fitted.width(), fitted.height());
}

void Viewport::draw_canvas(QPainter &p) {
  QSize avail = arenaWidget->size();
  if (avail.width() < 1 || avail.height() < 1) {
    return;
  }
  // Arena fills its widget (HUD lives in its own widget below).
  // Everything around the game pixels stays black (dark mode).
  QRect dest = arena_dest_rect(avail);
  int yOff = (avail.height() - dest.height()) / 2;
  if (yOff < 0) {
    yOff = 0;
  }
  dest.translate(0, yOff);
  p.fillRect(QRect(QPoint(0, 0), avail), Qt::black);

  if (cleared || paused) {
    p.fillRect(QRect(QPoint(0, 0), avail), Qt::black);
    if (paused) {
      p.setPen(Qt::white);
      QFont big = QApplication::font();
      big.setPixelSize(18);
      big.setBold(True);
      p.setFont(big);
      p.drawText(QRect(QPoint(0, 0), avail), Qt::AlignCenter, tr("Paused"));
    }
    return;
  }

  if (promptDifficulty) {
    QFont font = QApplication::font();
    QFontMetrics fm(font);
    int lineH = fm.lineSpacing();
    p.fillRect(QRect(QPoint(0, 0), avail), Qt::black);
    p.setPen(xvars.red);
    p.setFont(font);
    int y = yOff + xvars.fontSize.height();
    p.drawText(xvars.fontSize.width(), y, tr("Enter level of difficulty:"));
    y += lineH;
    for (int n = 0; n < DIFFICULTY_LEVELS_NUM; n++) {
      ostrstream str;
      if (n == ui->prompt_selected()) {
        str << "> ";
      } else {
        str << "  ";
      }
      str << "[" << n;
      if (n == DIFF_NORMAL) {
        str << ",space]  ";
      } else {
        str << "]        ";
      }
      str << difficultyLevels[n].name << ends;
      y += lineH;
      p.drawText(xvars.fontSize.width(), y, str.str());
      delete str.str();
    }
    return;
  }

  // Arena.
  p.drawImage(dest, arenaImage);

  // Centered arena message.
  if (arenaMessage) {
    p.setPen(xvars.arenaTextColor);
    p.setFont(xvars.bigFont);
    p.drawText(dest, Qt::AlignCenter, arenaMessage);
  }
}
