// Qt entry point: QApplication + non-blocking game loop (replaces x11/main.cpp).
// One singleShot tick = one turn: pre_clock, post_clock, quit check, then
// schedule the next turn after the remaining quanta. Never blocks the Qt
// event loop with select(): window-manager animations (maximize, etc.)
// stay smooth because control returns to Qt between turns. Standalone
// pacing is done by the singleShot delay itself; network roles get a
// zero-timeout socket pump (no sleep) before scheduling.

#include <QApplication>
#include <QPalette>
#include <QStyleFactory>
#include <QTimer>

#include <sys/time.h>

#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>

#include "neth.h"
#include "game.h"
#include "utils.h"

using namespace std;

class TurnStarter : public ITurnStarter {
public:
  TurnStarter(struct timeval *timer) : m_timer(timer) {}
  /* EFFECTS: Set timer to be the start time for the turn when
     startTurn() is called. */

  virtual void start_turn() {
    if (gettimeofday(m_timer, NULL) != 0) {
      cerr << "Error with gettimeofday()." << endl;
    }
  }

private:
  struct timeval *m_timer;
};

int main(int argc, char **argv) {
  // Prefer native Wayland when a compositor is present; otherwise let
  // Qt pick (X11/XCB, offscreen, ...). Must precede QApplication.
  if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
    if (qEnvironmentVariableIsSet("WAYLAND_DISPLAY")) {
      qputenv("QT_QPA_PLATFORM", "wayland");
    }
  }

  QApplication app(argc, argv);
  QApplication::setApplicationName("XEvil");
  QApplication::setOrganizationName("xevil");
  QApplication::setDesktopFileName("xevil-qt");
  QApplication::setWindowIcon(QIcon::fromTheme("xevil"));

  // Dark mode everywhere (menus, dialogs, buttons): Fusion style with
  // a dark palette, independent of the desktop theme.
  QApplication::setStyle(QStyleFactory::create("Fusion"));
  QPalette dark;
  dark.setColor(QPalette::Window, QColor(53, 53, 53));
  dark.setColor(QPalette::WindowText, Qt::white);
  dark.setColor(QPalette::Base, QColor(25, 25, 25));
  dark.setColor(QPalette::AlternateBase, QColor(53, 53, 53));
  dark.setColor(QPalette::ToolTipBase, QColor(25, 25, 25));
  dark.setColor(QPalette::ToolTipText, Qt::white);
  dark.setColor(QPalette::Text, Qt::white);
  dark.setColor(QPalette::Button, QColor(53, 53, 53));
  dark.setColor(QPalette::ButtonText, Qt::white);
  dark.setColor(QPalette::BrightText, Qt::red);
  dark.setColor(QPalette::Link, QColor(42, 130, 218));
  dark.setColor(QPalette::Highlight, QColor(42, 130, 218));
  dark.setColor(QPalette::HighlightedText, Qt::black);
  dark.setColor(QPalette::Disabled, QPalette::WindowText, QColor(127, 127, 127));
  dark.setColor(QPalette::Disabled, QPalette::Text, QColor(127, 127, 127));
  dark.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(127, 127, 127));
  dark.setColor(QPalette::Disabled, QPalette::Highlight, QColor(80, 80, 80));
  dark.setColor(QPalette::Disabled, QPalette::HighlightedText,
                QColor(127, 127, 127));
  QApplication::setPalette(dark);

  Utils::seed_random();

  GameP game = new Game(&argc, argv);

  struct timeval startTime;
  TurnStarter turnStarter(&startTime);
  turnStarter.start_turn();

  long total = 0;
  // Recursive singleShot chain: each turn schedules the next after the
  // leftover quanta, so the Qt event loop runs freely in between.
  // Must survive Game deletion on quit, hence the heap-held functor.
  auto step = std::make_shared<std::function<void()>>();
  *step = [&, step]() {
    if (!game) {
      return;
    }
    // Mark this turn's start first: pacing below measures processing
    // time only, the wait happens in the event loop.
    turnStarter.start_turn();
    Quanta quanta = game->get_quanta();

    // Clock the game
    total++;

    game->pre_clock();
    game->post_clock();

    if (game->show_stats() && !(total % Game::REPORT_TIME)) {
      cout << "total:" << total << endl;
    }

    // This should be the only place the app quits.
    if (game->quit_game()) {
      delete game;
      game = NULL;
      app.quit();
      return;
    }

    // Non-blocking pump for network roles (zero timeout: drain sockets,
    // no sleep). Standalone needs no pump at all. Preserve startTime
    // across the pump: yield(0) would reset it via TurnStarter.
    RoleP role = game->get_role();
    if (role && role->get_type() != R_STAND_ALONE) {
      struct timeval saved = startTime;
      game->yield(saved, 0, &turnStarter);
      startTime = saved;
    }

    // Pace via the event loop instead of select-sleep: return to Qt
    // now, wake up after the leftover quanta. WM animations run here.
    struct timeval now;
    gettimeofday(&now, NULL);
    long elapsed =
        (now.tv_sec - startTime.tv_sec) * 1000 +
        (now.tv_usec - startTime.tv_usec) / 1000;
    long remaining = (long)quanta - elapsed;
    if (remaining < 0) {
      remaining = 0;
    }
    if (remaining > 1000) {
      remaining = 999;  // same clamp as Role::compute_remaining
    }
    QTimer::singleShot((int)remaining, &app, *step);
  };
  QTimer::singleShot(0, &app, *step);

  int ret = app.exec();
  if (game) {
    delete game;
  }
  return ret;
}
