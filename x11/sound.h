/* XEvil sound.h -- X11 version with optional SDL2 backend.
 *
 * Legacy X11 build: dummy no-op SoundManager (original behavior).
 * Modern build (-DXEVIL_SDL_AUDIO=1): aliases SdlSoundManager
 * (sdl/xevil_sdl_sound.h) as SoundManager, providing SFX/music via
 * SDL2_mixer from assets/sounds/*.wav and assets/music/*.mid.
 * Game.cpp enables its sound blocks with
 *   #if WIN32 || defined(XEVIL_SDL_AUDIO)
 */

#ifndef SOUND_H
#define SOUND_H

#ifdef XEVIL_SDL_AUDIO

#include "utils.h"
#include "sound_cmn.h"
#include "../sdl/xevil_sdl_sound.h"
// SdlSoundManager is now named SoundManager in the SDL header, matching
// the forward declaration in cmn/locator.h. No typedef needed.
// SoundEvent and MAX_CHANNELS come from the SDL header.
#ifndef MAX_CHANNELS
#define MAX_CHANNELS 10
#endif

#else

#include "utils.h"
#include "sound_cmn.h"

struct SoundEvent {
  SoundEvent() {dummy = 0;}
  int dummy;
};

class SoundManager {
public:
  SoundManager(Boolean,Locator *) {}
  ~SoundManager() {}

  Boolean isSoundOn(){return False;}
  void turnOnoff(Boolean){}
  void setTrackVolume(int) {}
  void setEffectsVolume(int) {}
  int getTrackVolume(){return 0;}
  int getEffectsVolume(){return 0;}

  //  Boolean init(HWND hwndOwner);
  Boolean removeSound(unsigned int){return False;}
  Boolean playSound(unsigned int,int,int,Boolean,Boolean = False)
  {return False;}
  Boolean stopSound(unsigned int) {return False;}
  Boolean destroyAllSound() {return False;}

  Boolean submitRequest(SoundRequest) {return False;}
  SoundEvent getEvent(int) {SoundEvent ret; return ret;}
  void clearRegisteredSounds() {}

  void setKeyPosition(short,Pos){}
  Pos getKeyPosition(short){Pos ret; return ret;}
  void setNumKeyPositions(short){}
  short getNumKeyPositions(){return 0;}
};

#endif // XEVIL_SDL_AUDIO

#endif
