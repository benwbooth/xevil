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
  m_prevSys[0] = m_prevSys[1] = false;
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
    m_prevSys[0] = m_prevSys[1] = false;
  }
  m_num = found;
}

static bool btn(SDL_Gamepad *c, SDL_GamepadButton b) {
  return c && SDL_GetGamepadButton(c, b) != 0;
}

static void emitDirWeapon(XevilGamepadManager::KeySink sink, bool *prev,
                            int dx, int dy, bool fire) {
  // dx,dy in {-1,0,1}. Twin-stick: assert one movement-direction key
  // (IT_CENTER..IT_UP_R) plus the fire modifier (IT_WEAPON_CENTER).
  // KeyDispatcher turns fire+direction into IT_WEAPON_<dir> shots, and
  // fire alone into a facing-direction shot -- the same behavior as
  // keyboard fire+direction. Single emitter so aim and movement never
  // fight over the shared direction slots: the caller passes the
  // winning direction (aim wins while active).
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
  for (int k = 0; k <= 8; k++) {
    bool want = (k == key);
    if (want != prev[k]) {
      prev[k] = want;
      if (sink)
        sink(k, want);
    }
  }
  if (fire != prev[9]) {
    prev[9] = fire;
    if (sink)
      sink(9, fire);  // IT_WEAPON_CENTER
  }
}

void XevilGamepadManager::poll(const KeySink &sink, const KeySink &dualSink,
                               const KeySink &sysSink, int thresh) {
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

    // Left stick / d-pad: movement (IT_R..IT_UP_R, IT_CENTER idle).
    // Screen Y is down-positive in IT_* (DN=+1); SDL Y down is +.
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

    // Twin-stick aim: right stick only. Face buttons are inventory
    // (see below); right stick asserts direction + fire and KeyDispatcher
    // turns them into IT_WEAPON_<dir> shots.
    int adx = 0, ady = 0;
    bool aim = false;
    Sint16 rx = SDL_GetGamepadAxis(c, SDL_GAMEPAD_AXIS_RIGHTX);
    Sint16 ry = SDL_GetGamepadAxis(c, SDL_GAMEPAD_AXIS_RIGHTY);
    if (rx < -thresh) {
      adx = -1;
      aim = true;
    } else if (rx > thresh) {
      adx = 1;
      aim = true;
    }
    if (ry < -thresh) {
      ady = -1;
      aim = true;
    } else if (ry > thresh) {
      ady = 1;
      aim = true;
    }
    // Right trigger fires in the facing/last direction (no aim).
    bool rtFire =
        SDL_GetGamepadAxis(c, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 8000;
    if (aim) {
      emitDirWeapon(out, prev, adx, ady, true);
    } else {
      emitDirWeapon(out, prev, dx, dy, rtFire);
    }

    // Face-button inventory (A use / X change / B drop items,
    // Y change weapon) plus bumpers/triggers/BACK. Each vkey is
    // evaluated ONCE per poll from the OR of its sources: sequential
    // per-source edge emits would fight each other while held.
    struct VKeySrc {
      int vkey;
      bool want;
    };
    bool ltDown =
        SDL_GetGamepadAxis(c, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 8000;
    bool startWant = btn(c, SDL_GAMEPAD_BUTTON_START);
    VKeySrc srcs[] = {
        {10, (bool)(btn(c, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) ||
                    btn(c, SDL_GAMEPAD_BUTTON_NORTH))},  // weapon change
        {11, (bool)btn(c, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)},  // drop
        {12, (bool)(btn(c, SDL_GAMEPAD_BUTTON_SOUTH) || ltDown)},  // use
        {13, (bool)(btn(c, SDL_GAMEPAD_BUTTON_WEST) ||
                    btn(c, SDL_GAMEPAD_BUTTON_BACK))},  // change item
        {15, (bool)btn(c, SDL_GAMEPAD_BUTTON_GUIDE)},   // chat
    };
    for (size_t i = 0; i < sizeof(srcs) / sizeof(srcs[0]); i++) {
      if (srcs[i].want != prev[srcs[i].vkey]) {
        prev[srcs[i].vkey] = srcs[i].want;
        out(srcs[i].vkey, srcs[i].want);
      }
    }
    // B drops items (vkey 14); START is a system button. Qt routes it
    // to pause/dialogs via sysSink; legacy path (empty sysSink) keeps
    // it as item-drop on the pad sink, OR-ed with B.
    bool bWant = btn(c, SDL_GAMEPAD_BUTTON_EAST);
    if (sysSink) {
      if (bWant != prev[14]) {
        prev[14] = bWant;
        out(14, bWant);
      }
      if (startWant != m_prevSys[p]) {
        m_prevSys[p] = startWant;
        sysSink(14, startWant);
      }
    } else if ((startWant || bWant) != prev[14]) {
      prev[14] = startWant || bWant;
      out(14, prev[14]);
    }
  }
}
