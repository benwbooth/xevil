// SDL3 audio implementation of SoundManager.
// SFX: WAV decoded + resampled, played on a pool of streams (overlap).
// Music: OPL3 synth (libADLMIDI) rendered into a dedicated stream,
// pumped from the game loop (Ui::post_clock -> pumpMusic).
// Every failure path degrades to silent no-op; the game loop never blocks.

#include <SDL3/SDL.h>
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_iostream.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <iostream>
#include <map>
#include <string>

#ifdef XEVIL_OPL3
#include <adlmidi.h>
#endif

#include "xevil_sdl_sound.h"

using namespace std;

// SoundName -> wav basename (lowercase, see assets/SOUNDMAP.md).
static const char *sfxFiles[] = {
  0,  // 0 reserved
  0,  // SOUNDTRACK (unused)
  0,  // SOUNDTRACK_LEVELS (unused)
  0,  // SOUNDTRACK_SEAL (unused)
  "chainsw.wav",    // CHAINSAW_SOUND
  "fireball.wav",   // FLAMETHROWER
  "death.wav",      // DEATH
  "lemdeth.wav",    // SEAL_DEATH
  "lemdeth.wav",    // HUGGER_DEATH
  "frogdeth.wav",   // FROG_DEATH
  "breakdwn.wav",   // BREAKDOWN
  "bangbang.wav",   // BANG
  "pistol.wav",     // PISTOL
  "machgun.wav",    // MGUN
  "missile.wav",    // LAUNCHER
  "explosion.wav",  // EXPLOSION
  "dogdeath.wav",   // DOG_DEATH
  "laser.wav",      // LASER
  "heroatt.wav",    // HERO_ATTACK
  "ninjaatt.wav",   // NINJA_ATTACK
  "dogatt.wav",     // DOG_ATTACK
  "chpdeath.wav",   // CHOP_DEATH
  "doppel.wav",     // DOPPEL_USE
  "cloak.wav",      // CLOAK_USE
  "transmog.wav",   // TRANS_USE
  "shield.wav",     // SHIELD_USE
  "ninjadth.wav",   // NINJA_DEATH
  "froggun.wav",    // FROGGUN
  "lancer.wav",     // LANCER
  "swapper.wav",    // SWAPPER
  "fire.mid",       // FIRE_SOUNDTRACK (music slot, not sfx)
  "hive.mid",       // HIVE_SOUNDTRACK
  "kkkill.mid",     // KILL_SOUNDTRACK
  "babyseal.mid",   // SEAL_SOUNDTRACK
  "zeepeeg.mid",    // ZEEPEEG_SOUNDTRACK
  "nightsky.mid",   // NIGHTSKY_SOUNDTRACK
  "sweetdar.mid",   // SWEETDARK_SOUNDTRACK
  "newsong.mid",    // NEWSONG_SOUNDTRACK
};

static const char *musicFiles[] = {
  0,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0,
  "fire.mid",       // FIRE_SOUNDTRACK
  "hive.mid",       // HIVE_SOUNDTRACK
  "kkkill.mid",     // KILL_SOUNDTRACK
  "babyseal.mid",   // SEAL_SOUNDTRACK
  "zeepeeg.mid",    // ZEEPEEG
  "nightsky.mid",   // NIGHTSKY
  "sweetdar.mid",   // SWEETDARK
  "newsong.mid",    // NEWSONG
};

static const SoundName randomPool[] = {
  (SoundName)30, (SoundName)31, (SoundName)32, (SoundName)33,
  (SoundName)34, (SoundName)35, (SoundName)36, (SoundName)37,
};

#define XEVIL_AUDIO_RATE 44100

SoundManager::SoundManager(Boolean onoff, Locator *,
                                const char *assetsDir)
    : m_soundon(onoff), m_effectsvol(100), m_trackvol(100),
      m_locator(0), m_assetsDir(assetsDir ? assetsDir : "assets"),
      m_audioOk(False), m_audioTried(False), m_numLooping(0),
      m_numkeypositions(1), m_dev(0), m_rate(44100), m_musicStream(0),
      m_sfxNext(0),
#ifdef XEVIL_OPL3
      m_adl(0),
#endif
      m_musicPlaying(False), m_musicPaused(False), m_musicLoop(False) {
  // Nix/NixOS: allow XEVIL_ASSETS env to point at installed assets.
  if ((!assetsDir || !*assetsDir || !strcmp(assetsDir, "assets"))) {
    const char *env = getenv("XEVIL_ASSETS");
    if (env && *env)
      m_assetsDir = env;
  }
  for (int i = 0; i < MAX_CHANNELS; i++) {
    m_events[i].m_init = False;
    m_looping[i].m_init = False;
  }
  for (int i = 0; i < SFX_STREAMS; i++) {
    m_sfxStreams[i] = 0;
  }
  for (int i = 0; i < MAX_KEYPOS; i++)
    m_keypositions[i].set_zero();
}

SoundManager::~SoundManager() { destroyAllSound(); }

Boolean SoundManager::ensureAudio() {
  if (m_audioTried)
    return m_audioOk;
  m_audioTried = True;
  if ((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) == 0) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
      cerr << "xevil: SDL audio init failed: " << SDL_GetError() << endl;
      return m_audioOk = False;
    }
  }

  SDL_AudioSpec want;
  SDL_zero(want);
  want.freq = XEVIL_AUDIO_RATE;
  want.format = SDL_AUDIO_S16;
  want.channels = 2;
  SDL_AudioDeviceID dev =
      SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &want);
  if (!dev) {
    cerr << "xevil: cannot open audio device: " << SDL_GetError() << endl;
    return m_audioOk = False;
  }
  m_dev = (unsigned int)dev;

  // One music stream + a pool of SFX streams; SDL mixes bound streams.
  SDL_AudioSpec devSpec;
  devSpec.freq = XEVIL_AUDIO_RATE;
  devSpec.format = SDL_AUDIO_S16;
  devSpec.channels = 2;
  if (SDL_GetAudioDeviceFormat(dev, &devSpec, NULL) && devSpec.freq > 0) {
    // Use the real device rate for conversion targets.
    m_rate = devSpec.freq;
  }
  m_musicStream = SDL_CreateAudioStream(&devSpec, &devSpec);
  if (m_musicStream) {
    SDL_BindAudioStream(dev, m_musicStream);
  }
  for (int i = 0; i < SFX_STREAMS; i++) {
    m_sfxStreams[i] = SDL_CreateAudioStream(&devSpec, &devSpec);
    if (m_sfxStreams[i]) {
      SDL_BindAudioStream(dev, m_sfxStreams[i]);
    }
  }
  applyVolumes();
  SDL_ResumeAudioDevice(dev);
  return m_audioOk = True;
}

// Device rate is captured in m_rate at open; this helper covers the
// pre-open case (defaults to 44100).

void SoundManager::applyVolumes() {
  if (!m_audioOk || !m_dev) {
    return;
  }
  float mus = (float)m_trackvol / 100.0f;
  float sfx = (float)m_effectsvol / 100.0f;
  if (m_musicStream) {
    SDL_SetAudioStreamGain(m_musicStream, mus);
  }
  for (int i = 0; i < SFX_STREAMS; i++) {
    if (m_sfxStreams[i]) {
      SDL_SetAudioStreamGain(m_sfxStreams[i], sfx);
    }
  }
}

void SoundManager::setTrackVolume(int v) {
  m_trackvol = v;
  applyVolumes();
}

void SoundManager::setEffectsVolume(int v) {
  m_effectsvol = v;
  applyVolumes();
}

const char *SoundManager::fileForSfx(SoundName name) {
  int n = (int)name;
  if (n == SoundNames::SOUND_RANDOM) {
    n = (int)randomPool[rand() % (sizeof(randomPool) / sizeof(randomPool[0]))];
    // random pool entries are music; pick a neutral sfx instead
    return "pistol.wav";
  }
  if (n > 0 && (size_t)n < sizeof(sfxFiles) / sizeof(sfxFiles[0]))
    return sfxFiles[n];
  return 0;
}

const char *SoundManager::fileForMusic(SoundName name) {
  int n = (int)name;
  if (n == SoundNames::SOUND_RANDOM) {
    return musicFiles[(int)randomPool[rand() %
                                     (sizeof(randomPool) /
                                      sizeof(randomPool[0]))]];
  }
  if (n > 0 && (size_t)n < sizeof(musicFiles) / sizeof(musicFiles[0]))
    return musicFiles[n];
  return 0;
}

static void buildPath(char *out, size_t outN, const char *assetsDir,
                      const char *sub, const char *file) {
  snprintf(out, outN, "%s/%s/%s", assetsDir, sub, file);
}

// Decoded + converted SFX, one entry per file, freed in destroyAllSound.
struct SfxData {
  Uint8 *buf;
  int len;
};
static std::map<std::string, SfxData> s_sfxCache;

void *SoundManager::loadSfx(const char *path) {
  std::map<std::string, SfxData>::iterator it = s_sfxCache.find(path);
  if (it != s_sfxCache.end()) {
    return &it->second;
  }
  SDL_IOStream *io = SDL_IOFromFile(path, "rb");
  if (!io) {
    cerr << "xevil: cannot open sfx " << path << ": " << SDL_GetError()
         << endl;
    return 0;
  }
  SDL_AudioSpec wavSpec;
  Uint8 *wavBuf = 0;
  Uint32 wavLen = 0;
  if (!SDL_LoadWAV_IO(io, true, &wavSpec, &wavBuf, &wavLen)) {
    cerr << "xevil: cannot load sfx " << path << ": " << SDL_GetError()
         << endl;
    return 0;
  }
  SDL_AudioSpec devSpec;
  devSpec.freq = m_rate;
  devSpec.format = SDL_AUDIO_S16;
  devSpec.channels = 2;
  Uint8 *outBuf = wavBuf;
  int outLen = (int)wavLen;
  if (wavSpec.freq != devSpec.freq || wavSpec.format != devSpec.format ||
      wavSpec.channels != devSpec.channels) {
    Uint8 *convBuf = 0;
    int convLen = 0;
    if (!SDL_ConvertAudioSamples(&wavSpec, wavBuf, (int)wavLen, &devSpec,
                                 &convBuf, &convLen)) {
      cerr << "xevil: cannot convert sfx " << path << ": " << SDL_GetError()
           << endl;
      SDL_free(wavBuf);
      return 0;
    }
    SDL_free(wavBuf);
    outBuf = convBuf;
    outLen = convLen;
  }
  SfxData d;
  d.buf = outBuf;
  d.len = outLen;
  s_sfxCache[path] = d;
  return &s_sfxCache[path];
}

Boolean SoundManager::playSound(SoundName id, int pan, int vol, Boolean loop,
                                   Boolean) {
  if (!m_soundon)
    return False;
  const char *f = fileForSfx(id);
  if (!f)
    return False;
  if (!ensureAudio())
    return False;
  char path[1024];
  buildPath(path, sizeof(path), m_assetsDir, "sounds", f);
  SfxData *d = (SfxData *)loadSfx(path);
  if (!d) {
    return False;
  }
  // Round-robin over the pool so rapid shots overlap instead of queueing.
  SDL_AudioStream *st = 0;
  for (int i = 0; i < SFX_STREAMS; i++) {
    m_sfxNext = (m_sfxNext + 1) % SFX_STREAMS;
    if (m_sfxStreams[m_sfxNext]) {
      st = m_sfxStreams[m_sfxNext];
      break;
    }
  }
  if (!st) {
    return False;
  }
  // DirectSound-style levels from Game::play_sounds: vol in hundredths
  // of dB (0 = full), pan -10000 (left) .. 0 .. +10000 (right).
  // Apply per-sample so distance attenuation actually works; without
  // this every shot plays full-scale and the mix clips constantly.
  float g = vol >= 0 ? 1.0f : powf(10.0f, vol / 2000.0f);
  if (g < 0.001f) {
    return True;  // inaudible: count as played, skip the work
  }
  float pf = pan < -10000 ? -10000.0f : (pan > 10000 ? 10000.0f : (float)pan);
  float lg = (10000.0f - pf) / 10000.0f;
  float rg = (10000.0f + pf) / 10000.0f;
  if (lg > 1.0f) {
    lg = 1.0f;
  }
  if (rg > 1.0f) {
    rg = 1.0f;
  }
  int frames = d->len / 4;
  short *tmp = new short[(size_t)frames * 2];
  const short *src = (const short *)d->buf;
  for (int i = 0; i < frames; i++) {
    tmp[2 * i] = (short)(src[2 * i] * g * lg);
    tmp[2 * i + 1] = (short)(src[2 * i + 1] * g * rg);
  }
  Boolean ok = SDL_PutAudioStreamData(st, tmp, d->len) ? True : False;
  delete[] tmp;
  if (!ok) {
    return False;
  }
  if (loop) {
    // Looping one-shot SFX is unused by the game; queue twice so short
    // loops don't gap immediately. (True looping would need a repeat
    // stream; none of the callers use it.)
    SDL_PutAudioStreamData(st, d->buf, d->len);
  }
  return True;
}

static SDL_AudioStream *recreateStream(unsigned int dev, int rate,
                                        SDL_AudioStream *old, float gain) {
  if (old) {
    SDL_UnbindAudioStream(old);
    SDL_DestroyAudioStream(old);
  }
  SDL_AudioSpec spec;
  spec.freq = rate;
  spec.format = SDL_AUDIO_S16;
  spec.channels = 2;
  SDL_AudioStream *st = SDL_CreateAudioStream(&spec, &spec);
  if (st) {
    SDL_BindAudioStream((SDL_AudioDeviceID)dev, st);
    SDL_SetAudioStreamGain(st, gain);
  }
  return st;
}

Boolean SoundManager::stopSound(unsigned int) {
  if (!m_audioOk)
    return False;
  float sfx = (float)m_effectsvol / 100.0f;
  for (int i = 0; i < SFX_STREAMS; i++) {
    m_sfxStreams[i] =
        recreateStream(m_dev, m_rate, m_sfxStreams[i], sfx);
  }
  return True;
}

Boolean SoundManager::destroyAllSound() {
#ifdef XEVIL_OPL3
  if (m_adl) {
    adl_close((ADL_MIDIPlayer *)m_adl);
    m_adl = 0;
  }
#endif
  m_musicPlaying = False;
  m_musicLoop = False;
  for (std::map<std::string, SfxData>::iterator it = s_sfxCache.begin();
       it != s_sfxCache.end(); ++it) {
    SDL_free(it->second.buf);
  }
  s_sfxCache.clear();
  if (m_musicStream) {
    SDL_DestroyAudioStream(m_musicStream);
    m_musicStream = 0;
  }
  for (int i = 0; i < SFX_STREAMS; i++) {
    if (m_sfxStreams[i]) {
      SDL_DestroyAudioStream(m_sfxStreams[i]);
      m_sfxStreams[i] = 0;
    }
  }
  if (m_dev) {
    SDL_CloseAudioDevice((SDL_AudioDeviceID)m_dev);
    m_dev = 0;
  }
  m_audioOk = False;
  m_audioTried = False;
  return True;
}

void SoundManager::playMidi(SoundName name, Boolean loop, int) {
  if (!m_soundon)
    return;
  const char *f = fileForMusic(name);
  if (!f)
    return;
  if (!ensureAudio())
    return;
#ifdef XEVIL_OPL3
  ADL_MIDIPlayer *player = (ADL_MIDIPlayer *)m_adl;
  if (!player) {
    player = adl_init(m_rate);
    if (!player) {
      cerr << "xevil: cannot init OPL3 synth" << endl;
      return;
    }
    // Fast, low-CPU core; embedded GM bank 0.
    adl_setNumChips(player, 2);
    adl_switchEmulator(player, ADLMIDI_EMU_DOSBOX);
    adl_setBank(player, 0);
    m_adl = player;
  }
  char path[1024];
  buildPath(path, sizeof(path), m_assetsDir, "music", f);
  if (adl_openFile(player, path) != 0) {
    cerr << "xevil: cannot load music " << path << ": "
         << adl_errorInfo(player) << endl;
    m_musicPlaying = False;
    return;
  }
  adl_setLoopEnabled(player, loop ? 1 : 0);
  m_musicPlaying = True;
  m_musicPaused = False;
  m_musicLoop = loop ? True : False;
  applyVolumes();
#else
  // No MIDI synth in this build; music stays silent, SFX still work.
  (void)loop;
#endif
}

void SoundManager::pumpMusic() {
#ifdef XEVIL_OPL3
  if (!m_musicPlaying || m_musicPaused || !m_soundon || !m_adl ||
      !m_musicStream) {
    return;
  }
  // Keep ~1s buffered; generate in small chunks so a slow turn can't
  // burst unboundedly. All calls are on the game thread.
  const int targetBytes = m_rate * 2 /*ch*/ * 2 /*s16*/ * 1 /*sec*/;
  for (int guard = 0; guard < 8; guard++) {
    int queued = SDL_GetAudioStreamQueued(m_musicStream);
    if (queued < 0 || queued >= targetBytes) {
      break;
    }
    const int frames = 1024;
    static short pcm[1024 * 2];
    int got = adl_play((ADL_MIDIPlayer *)m_adl, frames * 2, pcm);
    if (got <= 0) {
      if (!m_musicLoop) {
        m_musicPlaying = False;
      }
      break;
    }
    SDL_PutAudioStreamData(m_musicStream, pcm, got * 2);
  }
#endif
}

void SoundManager::requestRandomMIDItrack(const char *, Boolean loop,
                                             int delay) {
  SoundName pick =
      randomPool[rand() % (sizeof(randomPool) / sizeof(randomPool[0]))];
  playMidi(pick, loop, delay);
}

void SoundManager::stopMIDI() {
  m_musicPlaying = False;
  m_musicPaused = False;
  if (m_musicStream) {
    float mus = (float)m_trackvol / 100.0f;
    m_musicStream = recreateStream(m_dev, m_rate, m_musicStream, mus);
  }
}

void SoundManager::pauseMIDI() {
  // Pause music only (SFX keep playing). The pump skips while paused;
  // buffered audio resumes in place.
  if (m_musicPlaying && !m_musicPaused && m_musicStream) {
    m_musicPaused = True;
    SDL_PauseAudioStreamDevice(m_musicStream);
  }
}

void SoundManager::resumeMIDI() {
  if (m_musicPaused && m_musicStream) {
    m_musicPaused = False;
    SDL_ResumeAudioStreamDevice(m_musicStream);
  }
}

Boolean SoundManager::submitRequest(SoundRequest req) {
  for (int i = 0; i < MAX_CHANNELS; i++) {
    if (!m_events[i].m_init) {
      m_events[i].m_init = True;
      m_events[i].position = req.get_pos();
      m_events[i].soundid = (unsigned int)req.get_sound_name();
      m_events[i].m_distance = 0;
      return True;
    }
  }
  return False;
}

SoundEvent SoundManager::getEvent(int idx) {
  SoundEvent e;
  if (idx >= 0 && idx < MAX_CHANNELS && m_events[idx].m_init) {
    e = m_events[idx];
    m_events[idx].m_init = False;
  }
  return e;
}

void SoundManager::clearRegisteredSounds() {
  for (int i = 0; i < MAX_CHANNELS; i++)
    m_events[i].m_init = False;
}

void SoundManager::setKeyPosition(short idx, Pos p) {
  if (idx >= 0 && idx < MAX_KEYPOS)
    m_keypositions[idx] = p;
}
Pos SoundManager::getKeyPosition(short idx) {
  if (idx >= 0 && idx < MAX_KEYPOS)
    return m_keypositions[idx];
  Pos z;
  z.set_zero();
  return z;
}
void SoundManager::setNumKeyPositions(short n) {
  if (n >= 0 && n <= MAX_KEYPOS)
    m_numkeypositions = n;
}
