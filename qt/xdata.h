// Qt platform header for XEvil: same contract as x11/xdata.h, but
// implemented with Qt (Wayland-native, no Xlib).
//
// cmn/ includes this file as "xdata.h" (bare name). The Qt build adds
// -Iqt ahead of -Ix11, so cmn picks this file up. XPM art in
// cmn/bitmaps uses the unix (char*) variant, selected by QT_BACKEND.

#ifndef QTXDATA_H
#define QTXDATA_H

#include <QColor>
#include <QFont>
#include <QImage>
#include <QPixmap>
#include <QSize>
#include <QTransform>

#include "utils.h"
#include "coord.h"

#define Xvars_WINDOW_BG_COLOR "gray70"
#define Xvars_WINDOW_BORDER_COLOR "grey40"

typedef Boolean XvarsValid;
#define XVARS_VALID_INIT False;

#define UI_KEYS_MAX IT_WEAPON_R

enum UIinput { UI_KEYS_RIGHT, UI_KEYS_LEFT, UI_INPUT_NONE };

// Only command is init graphics (kept for cmn signature compatibility).
enum IXCommand { IX_INIT };

// Rendering target: my Qt code passes a QImage buffer allocated per
// viewport. All draw_*() in qt/draw_qt.cpp paint into it with QPainter.
typedef QImage *CMN_DRAWABLE;

// Sprite + transparency. X11 kept separate pixmap/mask; Qt folds the
// mask into the image alpha at load time.
struct CMN_IMAGEDATA {
  QImage image;
};

// Pointer to XPM data (char*[] symbol), same as X11 so cmn/bitmaps need
// no changes. Cast back to (const char **) when loading.
typedef char *CMN_BITS_ID;

// Key events delivered to Game::process_event / Ui::process_event.
// Built by the Qt viewport widget from QKeyEvent.
struct QtKeyEvent {
  int qtKey;
  unsigned int qtMods;
  Boolean down;
};
typedef QtKeyEvent *CMN_EVENTDATA;

// X11 color name (e.g. "steelblue", "red2"). Mapped to QColor by
// Xvars::alloc_named_color().
typedef char *CMN_COLOR;

#define Xvars_BACKGROUND "light grey"

class Xvars {
public:
  enum {
    DISPLAYS_MAX = 1,
    DISPLAY_NAME_LENGTH = 80,
    HUMAN_COLORS_NUM = 6
  };

  // Colors used by the game UI.
  QColor white, black;
  QColor red, green;
  QColor arenaTextColor;
  QColor humanColors[HUMAN_COLORS_NUM];
  QColor windowBg;
  QColor windowBorder;

  // Fonts. font/bigFont mirror the X11 6x13/9x15 bitmap fonts using a
  // monospace system font; sizes are derived from metrics.
  QFont font;
  QFont bigFont;
  QSize fontSize;
  QSize bigFontSize;

  static const char *humanColorNames[HUMAN_COLORS_NUM];

  QColor alloc_named_color(const char *name,
                           QColor def = QColor()) const;
  /* EFFECTS: Map an X11 color name to QColor. Falls back to def
     (white when default-constructed-null). */

  Boolean is_valid(XvarsValid check) { return check; }
  void mark_valid(XvarsValid &val) { val = True; }

  Boolean load_pixmap(QImage *pixmap, QImage *mask, char **xpmBits);
  /* EFFECTS: Load an XPM into *pixmap (alpha from XPM mask).
     *mask is filled with a copy when non-NULL (kept for signature
     compatibility; Qt blends via alpha). Halves the image when
     !is_stretched(). */

  Boolean load_pixmap(QImage *pixmap, QImage *mask, char **xpmBits,
                      Boolean fullSize);

  void generate_pixmap_from_transform(QImage &dest, const QImage &src,
                                      const Size &srcSize,
                                      const TransformType *transforms,
                                      int tNum);
  /* EFFECTS: dest = transformed src (1-2 chained transforms). */

  // Stretch methods (2 = large viewport, 1 = small).
  Boolean is_stretched() { return stretch == 2; }

  int stretch_x(int val) { return stretch * val; }
  int stretch_y(int val) { return stretch * val; }
  inline Pos stretch_pos(const Pos &pos);
  inline QSize stretch_size_q(const QSize &size);
  Size stretch_size(const Size &size);
  Area stretch_area(const Area &area);

  int stretch;

  // Single-display Qt backend: viewport windows, not X displays.
  int dpyMax;

private:
  static QImage xpm_to_image(char **xpmBits, Boolean fullSize);
};

inline Pos Xvars::stretch_pos(const Pos &pos) {
  Pos ret(pos.x * stretch, pos.y * stretch);
  return ret;
}

inline QSize Xvars::stretch_size_q(const QSize &size) {
  return QSize(size.width() * stretch, size.height() * stretch);
}

inline Size Xvars::stretch_size(const Size &size) {
  Size ret;
  ret.set(size.width * stretch, size.height * stretch);
  return ret;
}

struct Wxdata {
  // Background color.
  QColor background;
  // Blocks.
  QImage blockImages[W_ALL_BLOCKS_NUM];
  // Posters.
  QImage posterImages[W_ALL_POSTERS_NUM];
  // Door, top and bottom.
  QImage doorImages[2];
  // Horizontal and vertical mover squares.
  QImage moverSquareImages[W_ALL_MOVER_SQUARES_NUM];
  // Mover itself.
  QImage moverImages[W_ALL_MOVERS_NUM];
  // Backgrounds behind players and world blocks.
  QImage backgroundImages[W_ALL_BACKGROUNDS_NUM];
  // Outsides drawn outside the world.
  QImage outsideImages[W_ALL_OUTSIDES_NUM];
};

struct OLxdata {
  // Double-buffer + scratch, owned here like the X11 pixmaps were.
  QImage buffer;
  QImage scratch;
  QImage tickImages[TICK_MAX][CO_DIR_HALF_PURE];
};

class FireXdata {
public:
  FireXdata() { valid = XVARS_VALID_INIT; }

  QImage image;
  XvarsValid valid;
};

class ProtectionXdata {
public:
  ProtectionXdata() { valid = XVARS_VALID_INIT; }

  QColor color;
  XvarsValid valid;
};

class MovingXdata {
public:
  MovingXdata() { valid = XVARS_VALID_INIT; offsetsValid = False; }

  XvarsValid valid;
  QImage images[CO_DIR_MAX][PH_ANIM_MAX];

  // Cached offsets, independent of init_x().
  Size offsets[CO_DIR_MAX];
  Boolean offsetsValid;
};

// Handle the black magic to be a UNIX Daemon.
class Daemon {
public:
  // First, just record the file name.
  Daemon(const char *fName);

  // Close out anything necessary.
  ~Daemon();

  const char *get_file_name();

  // 1) fork new process
  // 2) New session id
  // 3) change working directory to /tmp
  // 4) redirect all output from stdout and stderr to logfile
  void go();

private:
  void daemonize();

  const char *fname;
  int fd;
};

#endif
