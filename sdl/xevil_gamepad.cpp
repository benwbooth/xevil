// SDL3 gamepad polling -> virtual keys.
// No window required; uses SDL_INIT_GAMEPAD only. Audio stays on SDL2.

#include <SDL3/SDL.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_joystick.h>

#include <cstdio>
#include <cstring>

#include "xevil_gamepad.h"

XevilGamepadManager::XevilGamepadManager() : m_num(0) {
  m_pads[0] = m_pads[1] = 0;
  m_padIds[0] = m_padIds[1] = 0;
  memset(m_prevDown, 0, sizeof(m_prevDown));
}

XevilGamepadManager::~XevilGamepadManager() {
  for (int i = 0; i < m_num; i++) {
    if (m_pads[i]) {
      SDL_CloseGamepad((SDL_Gamepad *)m_pads[i]);
      m_pads[i] = 0;
    }
  }
  m_num = 0;
}

void XevilGamepadManager::open() {
  if ((SDL_WasInit(SDL_INIT_GAMEPAD) & SDL_INIT_GAMEPAD) == 0) {
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
      fprintf(stderr, "xevil: SDL gamepad init failed: %s\n", SDL_GetError());
      return;
    }
  }
  rescan();
}

void XevilGamepadManager::rescan() {
  int count = 0;
  SDL_JoystickID *ids = SDL_GetGamepads(&count);
  int found = 0;
  unsigned int newIds[2] = {0, 0};
  void *newPads[2] = {0, 0};

  // Keep already-open pads; open new ones (max 2).
  for (int i = 0; i < count && found < 2; i++) {
    SDL_JoystickID id = ids[i];
    int kept = -1;
    for (int k = 0; k < m_num; k++) {
      if (m_padIds[k] == (unsigned int)id) {
        kept = k;
        break;
      }
    }
    if (kept >= 0) {
      newPads[found] = m_pads[kept];
      newIds[found] = m_padIds[kept];
      m_pads[kept] = 0;  // don't close below
      found++;
      continue;
    }
    SDL_Gamepad *pad = SDL_OpenGamepad(id);
    if (!pad) {
      continue;
    }
    const char *name = SDL_GetGamepadName(pad);
    char *mapping = SDL_GetGamepadMapping(pad);
    fprintf(stderr, "xevil: gamepad %d: %s (%s)\n", found,
            name ? name : "unknown",
            mapping ? "mapped" : "NO MAPPING - left stick/dpad only");
    if (mapping) {
      SDL_free(mapping);
    }
    newPads[found] = pad;
    newIds[found] = (unsigned int)id;
    found++;
  }
  SDL_free(ids);

  // Close pads that disappeared.
  for (int k = 0; k < m_num; k++) {
    if (m_pads[k]) {
      fprintf(stderr, "xevil: gamepad %d disconnected\n", k);
      SDL_CloseGamepad((SDL_Gamepad *)m_pads[k]);
    }
  }

  m_pads[0] = newPads[0];
  m_pads[1] = newPads[1];
  m_padIds[0] = newIds[0];
  m_padIds[1] = newIds[1];
  if (found != m_num) {
    memset(m_prevDown, 0, sizeof(m_prevDown));
  }
  m_num = found;
}

static bool btn(SDL_Gamepad *c, SDL_GamepadButton b) {
  return c && SDL_GetGamepadButton(c, b) != 0;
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
  SDL_UpdateGamepads();
  // Pump OS events so udev/hotplug arrivals refresh SDL's device list.
  // Flush the queue afterwards: we poll state directly and never
  // dispatch SDL events, so don't let it grow unboundedly.
  SDL_PumpEvents();
  SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);

  // Hotplug check: rescan when the device set changes.
  {
    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    bool same = (count == m_num);
    if (same) {
      for (int i = 0; i < count && i < 2; i++) {
        bool known = false;
        for (int k = 0; k < m_num; k++) {
          if (m_padIds[k] == (unsigned int)ids[i]) {
            known = true;
            break;
          }
        }
        if (!known) {
          same = false;
          break;
        }
      }
    }
    SDL_free(ids);
    if (!same) {
      rescan();
    }
  }

  for (int p = 0; p < m_num && p < 2; p++) {
    SDL_Gamepad *c = (SDL_Gamepad *)m_pads[p];
    if (!c) {
      continue;
    }
    KeySink out = (p == 0) ? sink : (dualSink ? dualSink : KeySink());
    if (!out) {
      continue;
    }
    bool *prev = m_prevDown[p];

    int dx = 0, dy = 0;
    Sint16 lx = SDL_GetGamepadAxis(c, SDL_GAMEPAD_AXIS_LEFTX);
    Sint16 ly = SDL_GetGamepadAxis(c, SDL_GAMEPAD_AXIS_LEFTY);
    if (lx < -thresh)
      dx = -1;
    else if (lx > thresh)
      dx = 1;
    if (ly < -thresh)
      dy = -1;
    else if (ly > thresh)
      dy = 1;
    // D-pad overrides stick when pressed.
    if (btn(c, SDL_GAMEPAD_BUTTON_DPAD_LEFT))
      dx = -1;
    else if (btn(c, SDL_GAMEPAD_BUTTON_DPAD_RIGHT))
      dx = 1;
    if (btn(c, SDL_GAMEPAD_BUTTON_DPAD_UP))
      dy = -1;
    else if (btn(c, SDL_GAMEPAD_BUTTON_DPAD_DOWN))
      dy = 1;
    // Screen Y is down-positive in IT_* (DN=+1); SDL Y down is +.
    emitMove(out, prev, dx, dy);

    // Fire + weapon/item buttons. Index matches coord.h order.
    struct Map {
      SDL_GamepadButton sdl;
      int vkey;
    };
    static const Map maps[] = {
        {SDL_GAMEPAD_BUTTON_SOUTH, 9},          // IT_WEAPON_CENTER (A)
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 10},  // IT_WEAPON_CHANGE
        {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 11}, // IT_WEAPON_DROP
        {SDL_GAMEPAD_BUTTON_WEST, 12},           // IT_ITEM_USE (X)
        {SDL_GAMEPAD_BUTTON_BACK, 13},           // IT_ITEM_CHANGE
        {SDL_GAMEPAD_BUTTON_START, 14},          // IT_ITEM_DROP
        {SDL_GAMEPAD_BUTTON_GUIDE, 15},          // IT_CHAT
    };
    for (size_t i = 0; i < sizeof(maps) / sizeof(maps[0]); i++) {
      bool want = btn(c, maps[i].sdl);
      // Right trigger also fires.
      if (maps[i].vkey == 9) {
        Sint16 rt = SDL_GetGamepadAxis(c, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
        if (rt > 8000)
          want = true;
        // EAST (B) also fires for convenience.
        if (btn(c, SDL_GAMEPAD_BUTTON_EAST))
          want = true;
      }
      // NORTH (Y) also uses items.
      if (maps[i].vkey == 12 && btn(c, SDL_GAMEPAD_BUTTON_NORTH))
        want = true;
      if (want != prev[maps[i].vkey]) {
        prev[maps[i].vkey] = want;
        out(maps[i].vkey, want);
      }
    }

    // Right stick aims: while deflected, FIRE held + direction would
    // need aimed-shot routing in the viewport; movement-only here to
    // avoid misfires (same policy as before).
    (void)dx;
    (void)dy;
  }
}
