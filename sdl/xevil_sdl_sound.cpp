// SDL2_mixer implementation of SoundManager.
// Keeps game loop safe: every failure path returns False silently.

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <string>

#include <SDL2/SDL.h>
#include <SDL2/SDL_mixer.h>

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

SoundManager::SoundManager(Boolean onoff, Locator *,
                                const char *assetsDir)
    : m_soundon(onoff), m_effectsvol(100), m_trackvol(100),
      m_locator(0), m_assetsDir(assetsDir ? assetsDir : "assets"),
      m_audioOk(False), m_audioTried(False), m_numLooping(0),
      m_numkeypositions(1) {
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
  for (int i = 0; i < MAX_KEYPOS; i++)
    m_keypositions[i].set_zero();
}

SoundManager::~SoundManager() { destroyAllSound(); }

Boolean SoundManager::ensureAudio() {
  if (m_audioTried)
    return m_audioOk;
  m_audioTried = True;
  if (SDL_WasInit(SDL_INIT_AUDIO) == 0) {
    if (SDL_InitSubSystem(SDL_INIT_AUDIO | SDL_INIT_JOYSTICK |
                          SDL_INIT_GAMECONTROLLER) != 0) {
      cerr << "SDL audio init failed: " << SDL_GetError() << endl;
      return m_audioOk = False;
    }
  }
  if (Mix_OpenAudio(22050, MIX_DEFAULT_FORMAT, 2, 1024) != 0) {
    cerr << "Mix_OpenAudio failed: " << Mix_GetError() << endl;
    return m_audioOk = False;
  }
  Mix_AllocateChannels(16);
  return m_audioOk = True;
}

void SoundManager::applyVolumes() {
  if (!m_audioOk)
    return;
  int sfx = (m_effectsvol * MIX_MAX_VOLUME) / 100;
  int mus = (m_trackvol * MIX_MAX_VOLUME) / 100;
  Mix_Volume(-1, sfx);
  Mix_VolumeMusic(mus);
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

// One Mix_Chunk per file, freed in destroyAllSound.
static std::map<std::string, Mix_Chunk *> s_chunkCache;

Boolean SoundManager::playSound(SoundName id, int, int, Boolean loop,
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
  // Chunk cache: one Mix_Chunk per file, freed in destroyAllSound.
  // Avoids unbounded growth during rapid fire (foundation fix).
  Mix_Chunk *c = 0;
  std::map<std::string, Mix_Chunk *>::iterator it = s_chunkCache.find(path);
  if (it != s_chunkCache.end()) {
    c = it->second;
  } else {
    c = Mix_LoadWAV(path);
    if (!c) {
      cerr << "xevil: cannot load sfx " << path << ": " << Mix_GetError()
           << endl;
      return False;
    }
    s_chunkCache[path] = c;
  }
  int ch = Mix_PlayChannel(-1, c, loop ? -1 : 0);
  if (ch < 0) {
    return False;
  }
  (void)ch;
  return True;
}

Boolean SoundManager::stopSound(unsigned int) {
  if (!m_audioOk)
    return False;
  Mix_HaltChannel(-1);
  return True;
}

Boolean SoundManager::destroyAllSound() {
  for (std::map<std::string, Mix_Chunk *>::iterator it = s_chunkCache.begin();
       it != s_chunkCache.end(); ++it) {
    Mix_FreeChunk(it->second);
  }
  s_chunkCache.clear();
  if (m_audioOk) {
    Mix_HaltChannel(-1);
    Mix_HaltMusic();
    Mix_CloseAudio();
    m_audioOk = False;
    m_audioTried = False;
  }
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
  char path[1024];
  buildPath(path, sizeof(path), m_assetsDir, "music", f);
  Mix_Music *m = Mix_LoadMUS(path);
  if (!m) {
    cerr << "xevil: cannot load music " << path << ": " << Mix_GetError()
         << endl;
    return;
  }
  Mix_PlayMusic(m, loop ? -1 : 1);
  applyVolumes();
}

void SoundManager::requestRandomMIDItrack(const char *, Boolean loop,
                                             int delay) {
  SoundName pick =
      randomPool[rand() % (sizeof(randomPool) / sizeof(randomPool[0]))];
  playMidi(pick, loop, delay);
}

void SoundManager::stopMIDI() {
  if (m_audioOk)
    Mix_HaltMusic();
}
void SoundManager::pauseMIDI() {
  if (m_audioOk)
    Mix_PauseMusic();
}
void SoundManager::resumeMIDI() {
  if (m_audioOk)
    Mix_ResumeMusic();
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
