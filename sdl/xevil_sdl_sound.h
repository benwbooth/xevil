// XEVIL SDL audio backend — drop-in SoundManager for X11/Linux.
// API-compatible with win32/sound.h subset used by cmn/game.cpp, plus
// the dummy x11/sound.h methods, so game.cpp can enable it with
//   #if WIN32 || defined(XEVIL_SDL_AUDIO)
// SFX: assets/sounds/*.wav via SDL2_mixer.
// Music: assets/music/*.mid rendered through an OPL3 emulator
// (libADLMIDI, DosBox core) when XEVIL_OPL3 is set, else SDL_mixer.
// All missing-file / init failures degrade to no-op, never crashing
// the game loop.
#ifndef XEVIL_SDL_SOUND_H
#define XEVIL_SDL_SOUND_H

#include "utils.h"
#include "coord.h"
#include "streams.h"
#include "sound_cmn.h"
#include "id.h"
#include "area.h"

struct SoundEvent {
  SoundEvent() : soundid(0), m_init(False), m_distance(0) {}
  Pos position;
  unsigned int soundid;  // platform SoundName-as-UINT for playSoundById path
  Boolean m_init;
  int m_distance;
};

class Locator;

class SoundManager {
public:
  SoundManager(Boolean onoff, Locator *locator,
                  const char *assetsDir = 0);
  ~SoundManager();

  Boolean isSoundOn() { return m_soundon; }
  void turnOnoff(Boolean b) { m_soundon = b; }
  void setTrackVolume(int v) { m_trackvol = v; applyVolumes(); }
  void setEffectsVolume(int v) { m_effectsvol = v; applyVolumes(); }
  int getTrackVolume() { return m_trackvol; }
  int getEffectsVolume() { return m_effectsvol; }

  // init() kept for win32/sound.h parity (HWND version not needed on SDL).
  Boolean init() { return m_audioOk; }

  Boolean removeSound(unsigned int) { return True; }
  Boolean playSound(SoundName id, int pan, int vol, Boolean loop,
                    Boolean overrideDup = False);
  Boolean playSoundById(unsigned int id, int pan, int vol, Boolean loop,
                        Boolean overrideDup = False) {
    return playSound((SoundName)id, pan, vol, loop, overrideDup);
  }
  Boolean stopSound(unsigned int id);
  Boolean destroyAllSound();

  // MIDI / soundtrack (OPL3 via libADLMIDI when XEVIL_OPL3,
  // else SDL_mixer music channel).
  void playMidi(SoundName name, Boolean loop, int delay);
  void requestMIDItrack(unsigned int id, Boolean loop, int delay) {
    playMidi((SoundName)id, loop, delay);
  }
  void requestRandomMIDItrack(const char *, Boolean loop, int delay);
  void playMIDItrack() {}
  void stopMIDI();
  void pauseMIDI();
  void resumeMIDI();

  // CD audio: not supported on Linux port, stubs for game.cpp parity.
  void requestCDtrack(unsigned char, int) {}
  int playCDtrack() { return 0; }
  void stopCD() {}
  int getTrackCount() { return 0; }

  Boolean submitRequest(SoundRequest req);
  SoundEvent getEvent(int idx);
  void clearRegisteredSounds();

  void setKeyPosition(short idx, Pos p);
  Pos getKeyPosition(short idx);
  void setNumKeyPositions(short n);
  short getNumKeyPositions() { return m_numkeypositions; }

private:
  const char *fileForSfx(SoundName name);
  const char *fileForMusic(SoundName name);
  Boolean ensureAudio();
  void applyVolumes();
#ifdef XEVIL_OPL3
  // OPL3 music state. m_adl is ADL_MIDIPlayer* (void* keeps SDL/ADL
  // headers out of this header); m_musicDev is SDL_AudioDeviceID.
  Boolean ensureOplMusic();
  static void oplAudioCallback(void *userdata, unsigned char *stream, int len);
  void *m_adl;
  unsigned int m_musicDev;
  Boolean m_musicPlaying;
#endif

  Boolean m_soundon;
  int m_effectsvol;
  int m_trackvol;
  Locator *m_locator;
  const char *m_assetsDir;

  Boolean m_audioOk;
  Boolean m_audioTried;

  enum { MAX_CHANNELS = 10, MAX_KEYPOS = 6 };
  SoundEvent m_events[MAX_CHANNELS];
  SoundEvent m_looping[MAX_CHANNELS];
  int m_numLooping;
  Pos m_keypositions[MAX_KEYPOS];
  short m_numkeypositions;
};

// Alias kept for docs/README references.
typedef SoundManager SdlSoundManager;

#endif
