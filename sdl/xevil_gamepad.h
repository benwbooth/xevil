// Gamepad -> virtual-key injector for XEvil (SDL3 backend).
// Maps SDL3 gamepads to UI_KEYS_* virtual keys (0..UI_KEYS_MAX-1)
// and delivers them via a callback, typically Viewport::receive_key(key,down)
// or KeyState::set(key,down). This preserves KeyDispatcher latch/diagonal/
// priority logic (see docs/MODERNIZATION.md and input audit).
//
// Virtual key indices (coord.h): IT_CENTER=0, IT_R=1, IT_DN_R=2, IT_DN=3,
// IT_DN_L=4, IT_L=5, IT_UP_L=6, IT_UP=7, IT_UP_R=8, IT_WEAPON_CENTER=9,
// IT_WEAPON_CHANGE=10, IT_WEAPON_DROP=11, IT_ITEM_USE=12, IT_ITEM_CHANGE=13,
// IT_ITEM_DROP=14, IT_CHAT=15. UI_KEYS_MAX=16.
//
// Default map (twin-stick):
//   left stick / d-pad       -> movement (IT_R..IT_UP_R, IT_CENTER idle)
//   right stick              -> aim + fire in stick direction
//   X / Y / B / A            -> fire left / up / right / down
//                              (combos give diagonals)
//   RT                       -> fire in facing/last direction
//   LT                       -> IT_ITEM_USE
//   LB / RB                  -> IT_WEAPON_CHANGE / IT_WEAPON_DROP
//   BACK / START             -> IT_ITEM_CHANGE / IT_ITEM_DROP
//   GUIDE                    -> IT_CHAT
//
// Hotplug: the pad list is re-scanned every poll(), so controllers
// connected after launch (or taken over by Steam Input, which shows up
// as a virtual pad) are picked up automatically. Pads found are logged
// to stderr with their mapping status for diagnosis.
#ifndef XEVIL_GAMEPAD_H
#define XEVIL_GAMEPAD_H

#include <functional>

class XevilGamepadManager {
public:
  typedef std::function<void(int key, bool down)> KeySink;

  XevilGamepadManager();
  ~XevilGamepadManager();

  // Open gamepad subsystem and scan for available controllers. Safe to
  // call with no pad attached.
  void open();

  // Poll once per turn; emits key down/up transitions to sink.
  // stickThreshold: 0..32767, default 8000. Second pad maps to P2 keys
  // when dualSink is set, else ignored.
  void poll(const KeySink &sink, const KeySink &dualSink = KeySink(),
            int stickThreshold = 8000);

  int controllersFound() const { return m_num; }

private:
  void rescan();
  int m_num;
  void *m_pads[2];  // SDL_Gamepad pointers (SDL3 not exposed in header)
  unsigned int m_padIds[2];  // SDL_JoystickID for change detection
  bool m_prevDown[2][16];
};

#endif
