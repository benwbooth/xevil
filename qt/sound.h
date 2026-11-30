// Qt sound header: reuse the SDL backend (SFX + OPL3 music + gamepad
// live in sdl/, backend-neutral).
#ifndef QT_SOUND_H
#define QT_SOUND_H

#ifdef XEVIL_SDL_AUDIO
#include "../sdl/xevil_sdl_sound.h"
// SoundManager + SoundEvent come from the SDL header.
#ifndef MAX_CHANNELS
#define MAX_CHANNELS 10
#endif
#else
#include "utils.h"
#include "sound_cmn.h"

struct SoundEvent {
  SoundEvent() { dummy = 0; }
  int dummy;
};

class SoundManager {
public:
  SoundManager(Boolean, Locator *) {}
  ~SoundManager() {}

  Boolean isSoundOn() { return False; }
  void turnOnoff(Boolean) {}
  void setTrackVolume(int) {}
  void setEffectsVolume(int) {}
  int getTrackVolume() { return 0; }
  int getEffectsVolume() { return 0; }

  Boolean removeSound(unsigned int) { return False; }
  Boolean playSound(unsigned int, int, int, Boolean, Boolean = False) {
    return False;
  }
  Boolean stopSound(unsigned int) { return False; }
  Boolean destroyAllSound() { return False; }

  Boolean submitRequest(SoundRequest) { return False; }
  SoundEvent getEvent(int) {
    SoundEvent ret;
    return ret;
  }
  void clearRegisteredSounds() {}

  void setKeyPosition(short, Pos) {}
  Pos getKeyPosition(short) {
    Pos ret;
    return ret;
  }
  void setNumKeyPositions(short) {}
  short getNumKeyPositions() { return 0; }
};
#endif

#endif
