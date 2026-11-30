// Qt entry point: QApplication + QTimer game loop (replaces x11/main.cpp).
// One timer tick = one turn: pre_clock, post_clock, quit check, yield
// (yield paces standalone and pumps Client/Server sockets, as on X11).

#include <QApplication>
#include <QPalette>
#include <QStyleFactory>
#include <QTimer>

#include <sys/time.h>

#include <cstdlib>
#include <iostream>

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

  QTimer timer;
  long total = 0;
  QObject::connect(&timer, &QTimer::timeout, [&]() {
    Quanta quanta = game->get_quanta();
    if (timer.interval() != (int)quanta) {
      timer.setInterval((int)quanta);
    }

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

    // Let game decide how to throw time away (standalone pacing,
    // Client/Server socket pumps).
    game->yield(startTime, quanta, &turnStarter);
  });
  timer.start((int)game->get_quanta());

  int ret = app.exec();
  if (game) {
    delete game;
  }
  return ret;
}
