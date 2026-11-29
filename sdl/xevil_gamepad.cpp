// SDL2 GameController polling -> virtual keys.
// No window required; uses SDL_INIT_GAMECONTROLLER only.

#include <SDL2/SDL.h>

#include <cmath>
#include <cstring>

#include "xevil_gamepad.h"

struct PadState {
  SDL_GameController *ctl;
};

XevilGamepadManager::XevilGamepadManager() : m_num(0), m_impl(0) {
  memset(m_prevDown, 0, sizeof(m_prevDown));
}

XevilGamepadManager::~XevilGamepadManager() {
  PadState *pads = (PadState *)m_impl;
  if (pads) {
    for (int i = 0; i < m_num; i++)
      if (pads[i].ctl)
        SDL_GameControllerClose(pads[i].ctl);
    delete[] pads;
  }
}

void XevilGamepadManager::open() {
  if (SDL_WasInit(SDL_INIT_GAMECONTROLLER) == 0)
    SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK);
  int n = 0;
  for (int i = 0; i < SDL_NumJoysticks() && n < 2; i++)
    if (SDL_IsGameController(i))
      n++;
  PadState *pads = new PadState[2];
  pads[0].ctl = pads[1].ctl = 0;
  int k = 0;
  for (int i = 0; i < SDL_NumJoysticks() && k < n; i++) {
    if (!SDL_IsGameController(i))
      continue;
    SDL_GameController *c = SDL_GameControllerOpen(i);
    if (c)
      pads[k++].ctl = c;
  }
  // close old
  PadState *old = (PadState *)m_impl;
  if (old) {
    for (int i = 0; i < m_num; i++)
      if (old[i].ctl)
        SDL_GameControllerClose(old[i].ctl);
    delete[] old;
  }
  m_impl = pads;
  m_num = k;
}

static bool btn(SDL_GameController *c, SDL_GameControllerButton b) {
  return c && SDL_GameControllerGetButton(c, b) != 0;
}

static void emitMove(XevilGamepadManager::KeySink sink, bool *prev, int dx,
                     int dy) {
  // dx,dy in {-1,0,1}. Map to IT_* movement key index.
  int key = -1;
  if (dx == 0 && dy == 0)
    key = 0;  // IT_CENTER
  else if (dx == 1 && dy == 0)
    key = 1;  // IT_R
  else if (dx == 1 && dy == 1)
    key = 2;  // IT_DN_R
  else if (dx == 0 && dy == 1)
    key = 3;  // IT_DN
  else if (dx == -1 && dy == 1)
    key = 4;  // IT_DN_L
  else if (dx == -1 && dy == 0)
    key = 5;  // IT_L
  else if (dx == -1 && dy == -1)
    key = 6;  // IT_UP_L
  else if (dx == 0 && dy == -1)
    key = 7;  // IT_UP
  else if (dx == 1 && dy == -1)
    key = 8;  // IT_UP_R
  // Press exactly one movement key at a time (KeyDispatcher also handles
  // combos, but single-key is cleaner for sticks).
  for (int k = 0; k <= 8; k++) {
    bool want = (k == key);
    if (want != prev[k]) {
      prev[k] = want;
      if (sink)
        sink(k, want);
    }
  }
}

void XevilGamepadManager::poll(const KeySink &sink, const KeySink &dualSink,
                               int thresh) {
  SDL_GameControllerUpdate();
  PadState *pads = (PadState *)m_impl;
  for (int p = 0; p < m_num && p < 2; p++) {
    SDL_GameController *c = pads ? pads[p].ctl : 0;
    if (!c)
      continue;
    KeySink out = (p == 0) ? sink : (dualSink ? dualSink : KeySink());
    if (!out)
      continue;
    bool *prev = m_prevDown[p];

    int dx = 0, dy = 0;
    Sint16 lx = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX);
    Sint16 ly = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
    if (lx < -thresh)
      dx = -1;
    else if (lx > thresh)
      dx = 1;
    if (ly < -thresh)
      dy = -1;
    else if (ly > thresh)
      dy = 1;
    // D-pad overrides stick when pressed.
    if (btn(c, SDL_CONTROLLER_BUTTON_DPAD_LEFT))
      dx = -1;
    else if (btn(c, SDL_CONTROLLER_BUTTON_DPAD_RIGHT))
      dx = 1;
    if (btn(c, SDL_CONTROLLER_BUTTON_DPAD_UP))
      dy = -1;
    else if (btn(c, SDL_CONTROLLER_BUTTON_DPAD_DOWN))
      dy = 1;
    // Screen Y is down-positive in IT_* (DN=+1); SDL Y down is +.
    // Our mapping above uses dy=+1 as DN, matching SDL sign. Good.
    emitMove(out, prev, dx, dy);

    // Fire + weapon/item buttons. Index map matches coord.h order.
    struct Map {
      SDL_GameControllerButton sdl;
      int vkey;
    };
    static const Map maps[] = {
        {SDL_CONTROLLER_BUTTON_A, 9},             // IT_WEAPON_CENTER
        {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, 10},  // IT_WEAPON_CHANGE
        {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, 11}, // IT_WEAPON_DROP
        {SDL_CONTROLLER_BUTTON_Y, 12},            // IT_ITEM_USE
        {SDL_CONTROLLER_BUTTON_BACK, 13},          // IT_ITEM_CHANGE
        {SDL_CONTROLLER_BUTTON_START, 14},        // IT_ITEM_DROP
        {SDL_CONTROLLER_BUTTON_GUIDE, 15},        // IT_CHAT
    };
    for (size_t i = 0; i < sizeof(maps) / sizeof(maps[0]); i++) {
      bool want = btn(c, maps[i].sdl);
      // Right trigger also fires.
      if (maps[i].vkey == 9) {
        Sint16 rt = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
        if (rt > 8000)
          want = true;
        // B also fires for convenience.
        if (btn(c, SDL_CONTROLLER_BUTTON_B))
          want = true;
      }
      // X also item-use.
      if (maps[i].vkey == 12 && btn(c, SDL_CONTROLLER_BUTTON_X))
        want = true;
      if (want != prev[maps[i].vkey]) {
        prev[maps[i].vkey] = want;
        out(maps[i].vkey, want);
      }
    }

    // Right stick aims: while deflected, hold WEAPON_CENTER + direction.
    // KeyDispatcher turns hold+dir into IT_WEAPON_* aimed shots.
    // We already hold FIRE on RT/B; right-stick deflection additionally
    // presses the matching movement key? No — that would move the player.
    // Instead document: aim with right stick requires FIRE held; full
    // aimed-shot routing lands in Qt viewport (right-stick vector ->
    // dispatch). Foundation keeps movement-only to avoid misfires.
    (void)dx;
    (void)dy;
  }
}
