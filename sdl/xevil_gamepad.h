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
// Default map (twin-stick + face-button inventory):
//   left stick / d-pad       -> movement (IT_R..IT_UP_R, IT_CENTER idle)
//   right stick              -> aim + fire in stick direction
//   RT                       -> fire in facing/last direction
//   A / X / B                -> IT_ITEM_USE / IT_ITEM_CHANGE / IT_ITEM_DROP
//   Y                        -> IT_WEAPON_CHANGE (Halo-style, dup of LB)
//   LT                       -> IT_ITEM_USE (trigger ergonomics, dup of A)
//   LB / RB                  -> IT_WEAPON_CHANGE / IT_WEAPON_DROP
//   BACK                     -> IT_ITEM_CHANGE (dup of X)
//   START                    -> sysSink as vkey 14 (pause/dialogs on Qt),
//                              else IT_ITEM_DROP on the pad sink (legacy)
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
  // sysSink (optional): receives START (as vkey 14) for both pads, so a
  // frontend can route it to pause/dialogs instead of gameplay. When
  // empty (legacy/X11), START is delivered on the pad's normal sink.
  void poll(const KeySink &sink, const KeySink &dualSink = KeySink(),
            const KeySink &sysSink = KeySink(), int stickThreshold = 8000);

  int controllersFound() const { return m_num; }

private:
  void rescan();
  int m_num;
  void *m_pads[2];  // SDL_Gamepad pointers (SDL3 not exposed in header)
  unsigned int m_padIds[2];  // SDL_JoystickID for change detection
  bool m_prevDown[2][16];
  bool m_prevSys[2];  // START edge state per pad (sysSink routing)
};

#endif
