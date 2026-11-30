// Qt rendering backend: ports x11/draw.cpp to QPainter/QImage.
// Same function signatures (cmn headers use CMN_* abstractions); no Xlib,
// so the game runs on Wayland natively.
//
// Conventions mirror X11: areas in unstretched pixels, images stored
// stretched (halved for small viewports at load), sprite transparency
// via image alpha (mask folded in at load time).

#include "utils.h"
#include "coord.h"
#include "world.h"
#include "locator.h"
#include "physical.h"
#include "actual.h"
#include "viewport.h"

#include <QPainter>
#include <QPixmap>

#include <cmath>
#include <iostream>

using namespace std;

// Painter helper: clipped blit of a (possibly sub-)image onto the buffer.
// Coordinates are final (stretched) pixels.
static void blit(QImage *dst, const QImage &src, int dx, int dy, int dw,
                 int dh, int sx, int sy) {
  if (dst->isNull() || src.isNull() || dw <= 0 || dh <= 0) {
    return;
  }
  QRect srcRect(sx, sy, dw, dh);
  QRect imgRect(0, 0, src.width(), src.height());
  QRect ok = srcRect.intersected(imgRect);
  if (ok.isEmpty()) {
    return;
  }
  int ox = ok.x() - sx;
  int oy = ok.y() - sy;
  QPainter p(dst);
  p.drawImage(QRect(dx + ox, dy + oy, ok.width(), ok.height()), src, ok);
}

static void blit(QImage *dst, const QImage &src, int dx, int dy) {
  blit(dst, src, dx, dy, src.width(), src.height(), 0, 0);
}

// Fill helper.
static void fillRect(QImage *dst, const QColor &color, int x, int y, int w,
                     int h) {
  if (dst->isNull() || w <= 0 || h <= 0) {
    return;
  }
  QPainter p(dst);
  p.fillRect(QRect(x, y, w, h), color);
}

// Draw functions for World
void World::draw_square(CMN_DRAWABLE buffer, Xvars &xvars, int,
                        const Loc &l, int x, int y, Boolean reduceDraw) {
  if (!inside(l)) {
    // World::draw_outside() will take care of it.
    return;
  }

  int blockNum = themes[themeIndex].blockIndices[map[l.r][l.c]];

  // Draw union square, not regular square.
  if (unionSquares[l.r][l.c]) {
    assert(map[l.r][l.c] == Wempty || map[l.r][l.c] == Wwall);

    // Draw poster.
    if (unionSquares[l.r][l.c]->type == UN_POSTER) {
      if (!reduceDraw) {
        PosterSquare *pSquare = &unionSquares[l.r][l.c]->pSquare;
        const QImage &pix = xdata.posterImages[pSquare->poster];
        if (pix.isNull()) {
          return;
        }
        int sx = xvars.stretch_x(pSquare->loc.c * WSQUARE_WIDTH);
        int sy = xvars.stretch_y(pSquare->loc.r * WSQUARE_HEIGHT);
        int sw = xvars.stretch_x(WSQUARE_WIDTH);
        int sh = xvars.stretch_y(WSQUARE_HEIGHT);
        blit(buffer, pix, xvars.stretch_x(x), xvars.stretch_y(y), sw, sh, sx,
             sy);
      }
    }

    // Draw door.
    else if (unionSquares[l.r][l.c]->type == UN_DOOR) {
      int topBottom = unionSquares[l.r][l.c]->dSquare.topBottom;
      int doorNum = themes[themeIndex].doorBase + topBottom;
      const QImage &pix = xdata.doorImages[doorNum];
      blit(buffer, pix, xvars.stretch_x(x), xvars.stretch_y(y),
           xvars.stretch_x(WSQUARE_WIDTH), xvars.stretch_y(WSQUARE_HEIGHT), 0,
           0);
    }

    // Draw moverSquare.
    else if (unionSquares[l.r][l.c]->type == UN_MOVER) {
      // If moversquare goes through a wall, draw the wall first.
      if (map[l.r][l.c] == Wwall) {
        // Hack, rip out union square and draw just wall.
        UnionSquare *tmp = unionSquares[l.r][l.c];
        unionSquares[l.r][l.c] = NULL;
        // go recursive
        draw_square(buffer, xvars, 0, l, x, y, reduceDraw);
        unionSquares[l.r][l.c] = tmp;
      }

      int mSquareNum = themes[themeIndex].moverSquareBase +
                       unionSquares[l.r][l.c]->mSquare.orientation;
      const QImage &pix = xdata.moverSquareImages[mSquareNum];
      blit(buffer, pix, xvars.stretch_x(x), xvars.stretch_y(y),
           xvars.stretch_x(WSQUARE_WIDTH), xvars.stretch_y(WSQUARE_HEIGHT), 0,
           0);
    }
    // Unknown UnionSquare.
    else {
      assert(0);
    }
  }

  // Draw regular square, not union square.
  else {
    // World::draw_background() takes care of drawing empty squares.
    if (blockNum != Wempty) {
      const QImage &pix = xdata.blockImages[blockNum];
      blit(buffer, pix, xvars.stretch_x(x), xvars.stretch_y(y),
           xvars.stretch_x(WSQUARE_WIDTH), xvars.stretch_y(WSQUARE_HEIGHT), 0,
           0);
    }
  }
}

void World::draw_mover(CMN_DRAWABLE buffer, Xvars &xvars, int,
                       MoverP /* mover */, int x, int y) {
  int moverNum = themes[themeIndex].moverIndex;
  const QImage &pix = xdata.moverImages[moverNum];
  blit(buffer, pix, xvars.stretch_x(x), xvars.stretch_y(y),
       xvars.stretch_x(moverSize.width), xvars.stretch_y(moverSize.height), 0,
       0);
}

void World::draw_outside_offset(CMN_DRAWABLE dest, Xvars &xvars, int,
                                Size sourceOffset, const Area &destArea) {
  if (!xvars.is_valid(xValid)) {
    init_x(xvars, IX_INIT, NULL);
  }

  // Everything is already in window coordinates.
  Pos destPos = destArea.get_pos();
  Size destSize = destArea.get_size();

  const QImage &pix = xdata.outsideImages[outsideIndex];
  blit(dest, pix, destPos.x, destPos.y, destSize.width, destSize.height,
       sourceOffset.width, sourceOffset.height);
}

void World::draw_background(CMN_DRAWABLE buffer, Xvars &xvars, int,
                            Area area, Boolean background3D) {
  if (!xvars.is_valid(xValid)) {
    init_x(xvars, IX_INIT, NULL);
  }

  const QImage &bg = xdata.backgroundImages[backgroundIndex];
  if (bg.isNull()) {
    return;
  }

  Pos pos = xvars.stretch_pos(area.get_pos());
  Size size = xvars.stretch_size(area.get_size());

  // Move background at half the speed of the foreground.
  if (background3D) {
    pos.x /= W_BACKGROUNDRATE;
    pos.y /= W_BACKGROUNDRATE;
  }

  // The origin to use for tiling with the background.
  int tsX = -(pos.x % bg.width());
  int tsY = -(pos.y % bg.height());
  if (tsX > 0) {
    tsX -= bg.width();
  }
  if (tsY > 0) {
    tsY -= bg.height();
  }

  QPainter p(buffer);
  p.drawTiledPixmap(QRect(0, 0, size.width, size.height),
                    QPixmap::fromImage(bg), QPoint(tsX, tsY));
}

// Composite image over solid black (used for reduceDraw, where the X11
// build skips transparency and bakes black behind sprites).
static void blacken(QImage &img) {
  if (img.isNull()) {
    return;
  }
  QImage out(img.size(), QImage::Format_RGB32);
  out.fill(Qt::black);
  QPainter p(&out);
  p.drawImage(0, 0, img);
  p.end();
  img = out;
}

void World::init_x(Xvars &xvars, IXCommand, void *) {
  xdata.background = xvars.alloc_named_color(Xvars_BACKGROUND);

  // Regular blocks.
  int n;
  for (n = 0; n < W_ALL_BLOCKS_NUM; n++) {
    Boolean val = xvars.load_pixmap(&xdata.blockImages[n], NULL,
                                    (char **)blocksBits[n]);
    if (!val) {
      cerr << "Failed to load block " << n << endl;
    }
  }
  if (Viewport::get_reduce_draw()) {
    for (n = 0; n < W_ALL_BLOCKS_NUM; n++) {
      blacken(xdata.blockImages[n]);
    }
  }

  // Posters (title poster included in W_ALL_POSTERS_NUM).
  for (n = 0; n < W_ALL_POSTERS_NUM; n++) {
    Boolean val = xvars.load_pixmap(&xdata.posterImages[n], NULL,
                                    (char **)posters[n].id);
    if (!val) {
      cerr << "Failed to load poster " << n << endl;
    }
  }

  // Doors.
  for (n = 0; n < W_ALL_DOORS_NUM; n++) {
    Boolean val = xvars.load_pixmap(&xdata.doorImages[n], NULL,
                                    (char **)doorPixmapBits[n]);
    if (!val) {
      cerr << "Failed to load door block " << n << endl;
    }
  }

  // Mover squares.
  for (n = 0; n < W_ALL_MOVER_SQUARES_NUM; n++) {
    Boolean val = xvars.load_pixmap(&xdata.moverSquareImages[n], NULL,
                                    (char **)moverSquarePixmapBits[n]);
    if (!val) {
      cerr << "Failed to mover square " << n << endl;
    }
  }
  if (Viewport::get_reduce_draw()) {
    for (n = 0; n < W_ALL_MOVER_SQUARES_NUM; n++) {
      blacken(xdata.moverSquareImages[n]);
    }
  }

  // Movers.
  for (n = 0; n < W_ALL_MOVERS_NUM; n++) {
    Boolean val = xvars.load_pixmap(&xdata.moverImages[n], NULL,
                                    (char **)moverPixmapBits[n]);
    if (!val) {
      cerr << "Failed to load mover " << n << endl;
    }
  }

  // Backgrounds.
  for (n = 0; n < W_ALL_BACKGROUNDS_NUM; n++) {
    Boolean val = xvars.load_pixmap(&xdata.backgroundImages[n], NULL,
                                    (char **)backgrounds[n].id);
    if (!val) {
      cerr << "Failed to load background " << n << endl;
    }
  }

  // Outsides.
  for (n = 0; n < W_ALL_OUTSIDES_NUM; n++) {
    Boolean val = xvars.load_pixmap(&xdata.outsideImages[n], NULL,
                                    (char **)outsides[n].id);
    if (!val) {
      cerr << "Failed to load outside " << n << endl;
    }
  }

  xvars.mark_valid(xValid);
}

CMN_DRAWABLE Locator::get_scratch_buffer(Pos &pos, Xvars &, int) {
  pos.set_zero();
  return &xdata.scratch;
}

void Locator::init_x(Xvars &xvars, IXCommand command, void *) {
  assert(command == IX_INIT);
  assert(!xvars.is_valid(xValid));

  // Floating backbuffer.
  xdata.buffer = QImage(xvars.stretch_x(OL_GRID_COL_MAX * WSQUARE_WIDTH),
                        xvars.stretch_y(OL_GRID_ROW_MAX * WSQUARE_HEIGHT),
                        QImage::Format_RGB32);
  // Scratch buffer for drawing tricks (cloaks).
  xdata.scratch = QImage(xvars.stretch_x(OL_GRID_COL_MAX * WSQUARE_WIDTH),
                         xvars.stretch_y(OL_GRID_ROW_MAX * WSQUARE_HEIGHT),
                         QImage::Format_RGB32);

  // Tick marks. Load base bitmaps, then auto-generate the rest via
  // transforms (same scheme as the X11 backend).
  TickType tt;
  int hp;
  for (hp = 0; hp < CO_DIR_HALF_PURE; hp++) {
    for (tt = 0; tt < TICK_MAX; tt++) {
      Dir dir = Coord::half_pure_to_pure(hp);
      if (Transform2D::is_base(dir, NULL)) {
        assert(tickPixmapBits[tt][hp] != PH_AUTO_GEN);
        xvars.load_pixmap(&xdata.tickImages[tt][hp], NULL,
                          (char **)tickPixmapBits[tt][hp]);
      }
    }
  }

  for (tt = 0; tt < TICK_MAX; tt++) {
    for (hp = 0; hp < CO_DIR_HALF_PURE; hp++) {
      Dir dir = Coord::half_pure_to_pure(hp);
      if (!Transform2D::is_base(dir, NULL)) {
        assert(tickPixmapBits[tt][hp] == PH_AUTO_GEN);
        Dir base = Transform2D::get_base(dir, NULL);
        int baseHP = Coord::pure_to_half_pure(base);
        int tNum;
        const TransformType *transforms =
            Transform2D::get_transforms(tNum, dir, NULL);
        xvars.generate_pixmap_from_transform(
            xdata.tickImages[tt][hp], xdata.tickImages[tt][baseHP],
            tickSizes[baseHP], transforms, tNum);
      }
    }
  }

  xvars.mark_valid(xValid);
}

Boolean Locator::draw_tick(TickType tt, CMN_DRAWABLE window, Xvars &xvars,
                           int, const Size &windowSize, Dir tickDir,
                           int offset) {
  if (!xvars.is_valid(xValid)) {
    init_x(xvars, IX_INIT, NULL);
  }

  int hp = Coord::pure_to_half_pure(tickDir);

  // Stretched coordinates.
  Pos destPos;
  Size tSize = xvars.stretch_size(tickSizes[hp]);

  // Set X coordinate of destPos.
  switch (tickDir) {
  case CO_R:
  case CO_DN_R:
  case CO_UP_R:
    destPos.x = windowSize.width - tSize.width;
    break;
  case CO_DN:
  case CO_UP:
    destPos.x = offset - (tSize.width >> 1);
    break;
  case CO_DN_L:
  case CO_L:
  case CO_UP_L:
    destPos.x = 0;
    break;
  default:
    assert(0);
  }

  // Set Y coordinate of destPos.
  switch (tickDir) {
  case CO_R:
  case CO_L:
    destPos.y = offset - (tSize.height >> 1);
    break;
  case CO_DN_R:
  case CO_DN:
  case CO_DN_L:
    destPos.y = windowSize.height - tSize.height;
    break;
  case CO_UP_L:
  case CO_UP:
  case CO_UP_R:
    destPos.y = 0;
    break;
  default:
    assert(0);
  }

  blit(window, xdata.tickImages[tt][hp], destPos.x, destPos.y, tSize.width,
       tSize.height, 0, 0);
  return True;
}

void Fire::init_x(Xvars &xvars, IXCommand command, void *) {
  assert(!xvars.is_valid(xdata.valid));
  assert(command == IX_INIT);

  Boolean val = xvars.load_pixmap(&xdata.image, NULL, (char **)fireBits);
  if (!val) {
    cerr << "Failed to load fire graphics." << endl;
  }

  xvars.mark_valid(xdata.valid);
}

// Draw functions for Physical.
void Protection::draw(CMN_DRAWABLE buffer, Xvars &xvars, int,
                      const Area &bufArea) {
  if (!xvars.is_valid(pXdata->valid)) {
    init_x(xvars, IX_INIT, NULL, *prc, *pXdata);
  }

  Pos pos;
  Size size;
  area.get_rect(pos, size);
  Size offset = area - bufArea;

  QPainter p(buffer);
  QPen pen(pXdata->color);
  p.setPen(pen);
  p.drawRect(xvars.stretch_x(offset.width), xvars.stretch_y(offset.height),
             xvars.stretch_x(size.width - 1),
             xvars.stretch_y(size.height - 1));
}

void Moving::draw(CMN_DRAWABLE buffer, Xvars &xvars, int dpyNum,
                  const Area &bufArea) {
  // Initialize X variables if necessary.
  if (!xvars.is_valid(movingXdata->valid)) {
    init_x(xvars, IX_INIT, NULL, *mc, *movingXdata);
  }

  Pos pos;
  Size size;
  area.get_rect(pos, size);
  Size offset = area - bufArea;

  int sx = xvars.stretch_x(offset.width);
  int sy = xvars.stretch_y(offset.height);
  int sw = xvars.stretch_x(size.width);
  int sh = xvars.stretch_y(size.height);

  CMN_IMAGEDATA imageData;
  get_pixmap_mask(xvars, dpyNum, imageData, dir, movingAnimNum);
  const QImage &pixmap = imageData.image;

  if (is_invisible()) {
    // Cloak distortion: draw the background shifted vertically with
    // wrap-around, then the sprite translucently on top.
    LocatorP locator = get_locator();
    Pos dummy;
    QImage *scratch = locator->get_scratch_buffer(dummy, xvars, dpyNum);
    if (!scratch->isNull() && !buffer->isNull()) {
      QPainter p(buffer);
      QImage region = buffer->copy(sx, sy, sw, sh);
      int shift = xvars.stretch_y(3);
      p.drawImage(QRect(sx, sy, sw, sh - shift), region,
                  QRect(0, shift, sw, sh - shift));
      p.drawImage(QRect(sx, sy + sh - shift, sw, shift), region,
                  QRect(0, 0, sw, shift));
      p.setOpacity(0.35);
      p.drawImage(QRect(sx, sy, sw, sh), pixmap,
                  QRect(0, 0, pixmap.width(), pixmap.height()));
      p.end();
    }
    return;
  }

  blit(buffer, pixmap, sx, sy, sw, sh, 0, 0);
}

void Moving::get_pixmap_mask(Xvars &, int, CMN_IMAGEDATA &imageData, Dir dir,
                             int animNum) {
  imageData.image = movingXdata->images[dir][animNum];
}

// Draw functions for Actual
void Explosion::draw(CMN_DRAWABLE buffer, Xvars &xvars, int,
                     const Area &bufArea) {
  Pos pos;
  Size size;
  area.get_rect(pos, size);
  Size offset = area - bufArea;

  QPainter p(buffer);
  p.setBrush(Qt::black);
  p.setPen(Qt::NoPen);
  p.drawEllipse(xvars.stretch_x(offset.width),
                xvars.stretch_y(offset.height), xvars.stretch_x(size.width),
                xvars.stretch_y(size.height));
}

void Fire::draw(CMN_DRAWABLE buffer, Xvars &xvars, int,
                const Area &bufArea) {
  // Initialize X variables if necessary.
  if (!xvars.is_valid(xdata.valid)) {
    init_x(xvars, IX_INIT, NULL);
  }

  const Area &area = get_area();
  Pos pos;
  Size size;
  area.get_rect(pos, size);
  Size offset = area - bufArea;
  Size sizeMax = Fire::get_size_max();

  // Grab a random part of the source bitmap.
  Pos srcPos(Utils::choose(sizeMax.width - size.width + 1),
             Utils::choose(sizeMax.height - size.height + 1));

  blit(buffer, xdata.image, xvars.stretch_x(offset.width),
       xvars.stretch_y(offset.height), xvars.stretch_x(size.width),
       xvars.stretch_y(size.height), xvars.stretch_x(srcPos.x),
       xvars.stretch_y(srcPos.y));
}

void Protection::init_x(Xvars &xvars, IXCommand, void *,
                        const ProtectionContext &prc, ProtectionXdata &pXdata) {
  assert(!xvars.is_valid(pXdata.valid));
  pXdata.color = xvars.alloc_named_color(prc.colorName, Qt::black);
  xvars.mark_valid(pXdata.valid);
}

void Moving::init_x(Xvars &xvars, IXCommand command, void *,
                    const MovingContext &mc, MovingXdata &movingXdata) {
  assert(!xvars.is_valid(movingXdata.valid));
  assert(command == IX_INIT);

  // Load all non-autogenerated bitmaps (the base bitmaps).
  for (int n = 0; n < CO_DIR_MAX; n++) {
    if (mc.animMax[n] == 0 || mc.pixmapBits[n][0] == PH_AUTO_GEN) {
      continue;
    }

    for (int m = 0; m < mc.animMax[n]; m++) {
      assert(mc.useXPM);
      Boolean val = xvars.load_pixmap(&movingXdata.images[n][m], NULL,
                                      (char **)mc.pixmapBits[n][m]);
      if (!val) {
        cerr << "load_pixmap() failed for " << mc.physicalContext.className
             << " dir=" << n << " animNum=" << m << endl;
      }
    }
  }

  // Auto generate the PH_AUTO_GEN pixmaps via transforms.
  for (int n = 0; n < CO_DIR_MAX; n++) {
    if (mc.animMax[n] == 0 || mc.pixmapBits[n][0] != PH_AUTO_GEN) {
      continue;
    }

    Dir base = Transform2D::get_base(n, mc.transformOverride);
    int tNum;
    const TransformType *transforms =
        Transform2D::get_transforms(tNum, n, mc.transformOverride);

    for (int m = 0; m < mc.animMax[n]; m++) {
      xvars.generate_pixmap_from_transform(movingXdata.images[n][m],
                                            movingXdata.images[base][m],
                                            mc.sizes[base], transforms, tNum);
    }
  }

  xvars.mark_valid(movingXdata.valid);
}
