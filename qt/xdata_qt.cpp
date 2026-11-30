// Qt Xvars implementation + Daemon. No Xlib; all pixmaps are QImage.
#include "xdata.h"

#include "area.h"

#include <QFontDatabase>
#include <QFontMetrics>
#include <QPainter>
#include <QTransform>

#include <cstdlib>
#include <cstring>
#include <iostream>

#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <sysexits.h>

using namespace std;

const char *Xvars::humanColorNames[Xvars::HUMAN_COLORS_NUM] = {
    "blue", "brown", "black", "purple", "green4", "pink3",
};

// X11 rgb.txt values for every color name the game + art use.
// (QColor only knows SVG names; X11 grays, red2/green1, chocolate3,
// etc. are mapped here. Lookup is case-insensitive.)
struct ColorEntry {
  const char *name;
  const char *hex;
};

static const ColorEntry x11Colors[] = {
    {"antiquewhite3", "#cdc0b0"},
    {"azure", "#f0ffff"},
    {"bisque4", "#8b7d6b"},
    {"black", "#000000"},
    {"blue", "#0000ff"},
    {"blue2", "#0000ee"},
    {"brown", "#a52a2a"},
    {"brown2", "#ee3b3b"},
    {"brown4", "#8b2323"},
    {"chocolate3", "#cd661d"},
    {"chocolate4", "#8b4513"},
    {"cyan", "#00ffff"},
    {"gray", "#bebebe"},
    {"gray30", "#4d4d4d"},
    {"gray40", "#666666"},
    {"gray45", "#737373"},
    {"gray60", "#999999"},
    {"gray70", "#b3b3b3"},
    {"gray80", "#cccccc"},
    {"green", "#00ff00"},
    {"green1", "#00ff00"},
    {"green3", "#00cd00"},
    {"green4", "#008b00"},
    {"grey40", "#666666"},
    {"lightgrey", "#d3d3d3"},
    {"lightgray", "#d3d3d3"},
    {"olivedrab", "#6b8e23"},
    {"orangered", "#ff4500"},
    {"orange", "#ffa500"},
    {"pink3", "#cd919e"},
    {"purple", "#a020f0"},
    {"red", "#ff0000"},
    {"red1", "#ff0000"},
    {"red2", "#ee0000"},
    {"red4", "#8b0000"},
    {"steelblue", "#4682b4"},
    {"tan", "#d2b48c"},
    {"white", "#ffffff"},
    {"yellow", "#ffff00"},
    {0, 0},
};

QColor Xvars::alloc_named_color(const char *name, QColor def) const {
  if (!name || !name[0]) {
    return def.isValid() ? def : white;
  }
  // Case-insensitive X11 lookup.
  char lower[64];
  size_t n = strlen(name);
  if (n >= sizeof(lower)) {
    n = sizeof(lower) - 1;
  }
  for (size_t i = 0; i < n; i++) {
    lower[i] = (char)tolower(name[i]);
  }
  lower[n] = '\0';
  // "light grey" (X11, with space) -> lightgrey.
  char nospace[64];
  {
    size_t j = 0;
    for (size_t i = 0; lower[i] && j + 1 < sizeof(nospace); i++) {
      if (lower[i] != ' ') {
        nospace[j++] = lower[i];
      }
    }
    nospace[j] = '\0';
  }
  for (const ColorEntry *e = x11Colors; e->name; e++) {
    if (!strcmp(nospace, e->name)) {
      return QColor(e->hex);
    }
  }
  QColor c(name);
  if (c.isValid()) {
    return c;
  }
  cerr << "Warning: unable to allocate color " << name << "." << endl;
  return def.isValid() ? def : white;
}

// Convert XPM data to QImage with alpha. Halve dimensions when the
// viewport class is small (unstretched), mirroring unstretch_image().
QImage Xvars::xpm_to_image(char **xpmBits, Boolean fullSize) {
  if (!xpmBits) {
    return QImage();
  }
  QPixmap pm((const char *const *)xpmBits);
  if (pm.isNull()) {
    return QImage();
  }
  QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
  if (!fullSize) {
    img = img.scaled(img.width() / 2, img.height() / 2, Qt::IgnoreAspectRatio,
                     Qt::FastTransformation);
  }
  return img;
}

Boolean Xvars::load_pixmap(QImage *pixmap, QImage *mask, char **xpmBits) {
  return load_pixmap(pixmap, mask, xpmBits, is_stretched());
}

Boolean Xvars::load_pixmap(QImage *pixmap, QImage *mask, char **xpmBits,
                           Boolean fullSize) {
  if (!pixmap || !xpmBits) {
    return False;
  }
  *pixmap = xpm_to_image(xpmBits, fullSize);
  if (pixmap->isNull()) {
    return False;
  }
  if (mask) {
    *mask = *pixmap;
  }
  return True;
}

static QTransform transform_for(TransformType tt) {
  switch (tt) {
  case TR_RT_1:
    return QTransform().rotate(90);
  case TR_RT_2:
    return QTransform().rotate(180);
  case TR_RT_3:
    return QTransform().rotate(270);
  case TR_RF_X:
    return QTransform().scale(-1, 1);
  case TR_NONE:
  default:
    return QTransform();
  }
}

void Xvars::generate_pixmap_from_transform(QImage &dest, const QImage &src,
                                           const Size &,
                                           const TransformType *transforms,
                                           int tNum) {
  QImage cur = src;
  for (int i = 0; i < tNum; i++) {
    cur = cur.transformed(transform_for(transforms[i]),
                          Qt::FastTransformation);
  }
  dest = cur;
}

Area Xvars::stretch_area(const Area &area) {
  Pos pos = stretch_pos(area.get_pos());
  Size size = stretch_size(area.get_size());
  Area ret(pos, size);
  return ret;
}

// Daemon: same POSIX behavior as the X11 version.
Daemon::Daemon(const char *fName) { fname = fName; }

Daemon::~Daemon() {}

const char *Daemon::get_file_name() { return fname; }

void Daemon::daemonize() {
  int childpid = fork();

  if (childpid == -1) {
    cerr << "Failed to fork" << endl;
    exit(1);
  }

  if (childpid != 0) {
    exit(0);  // parent exits
  }

  // child continues
  setsid();

  chdir("/tmp");

  // redirect stdout and stderr to logfile
  fd = open(fname, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd == -1) {
    cerr << "Failed to open log file" << endl;
    exit(1);
  }
  dup2(fd, 1);
  dup2(fd, 2);
}

void Daemon::go() { daemonize(); }
