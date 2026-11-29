# XEvil sound asset map (Linux/SDL port)

Source: `win32/res/` (original Windows `WAVE`/`MIDI` resources) copied to
`assets/sounds/*.wav` and `assets/music/*.mid` lowercased.

## SFX: SoundName -> file

Enum: `cmn/sound_cmn.h` `SoundNames::`.

| SoundName enum | Win resource | File | Note |
|---|---|---|---|
| CHAINSAW_SOUND | IDW_CHAINSAW_SOUND | `chainsw.wav` | |
| FLAMETHROWER | IDW_FLAMETHROWER | `fireball.wav` | flamethrower uses fireball sample |
| DEATH | IDW_DEATH | `death.wav` | |
| SEAL_DEATH | IDW_SEAL_DEATH | `lemdeth.wav` | |
| HUGGER_DEATH | IDW_HUGGER_DEATH | `lemdeth.wav` | same sample as seal (upstream) |
| FROG_DEATH | IDW_FROG_DEATH | `frogdeth.wav` | |
| BREAKDOWN | IDW_BREAKDOWN | `breakdwn.wav` | |
| BANG | IDW_BANG | `bangbang.wav` | |
| PISTOL | IDW_PISTOL | `pistol.wav` | |
| MGUN | IDW_MGUN | `machgun.wav` | |
| LAUNCHER | IDW_LAUNCHER | `missile.wav` | |
| EXPLOSION | IDW_EXPLOSION | `explosion.wav` | |
| DOG_DEATH | IDW_DOG_DEATH | `dogdeath.wav` | |
| LASER | IDW_LASER | `laser.wav` | |
| HERO_ATTACK | IDW_HERO_ATTACK | `heroatt.wav` | |
| NINJA_ATTACK | IDW_NINJA_ATTACK | `ninjaatt.wav` | |
| DOG_ATTACK | IDW_DOG_ATTACK | `dogatt.wav` | |
| CHOP_DEATH | IDW_CHOP_DEATH | `chpdeath.wav` | |
| DOPPEL_USE | IDW_DOPPEL_USE | `doppel.wav` | |
| CLOAK_USE | IDW_CLOAK_USE | `cloak.wav` | |
| TRANS_USE | IDW_TRANS_USE | `transmog.wav` | |
| SHIELD_USE | IDW_SHIELD_USE | `shield.wav` | |
| NINJA_DEATH | IDW_NINJA_DEATH | `ninjadth.wav` | |
| FROGGUN | IDW_FROGGUN | `froggun.wav` | |
| LANCER | IDW_LANCER | `lancer.wav` | |
| SWAPPER | IDW_SWAPPER | `swapper.wav` | |
| SOUNDTRACK / SOUNDTRACK_LEVELS / SOUNDTRACK_SEAL | IDW_SOUNDTRACK* | (unused, 0 on win32) | style soundtrack, not a wav |

Unused in map but shipped: `bang.wav`, `frog.wav`, `woob.wav`.

All WAVs are 11025 Hz PCM (8/16-bit mono) — play as-is via SDL_mixer.

## Music: SoundName -> file

| SoundName | Win resource | File |
|---|---|---|
| SEAL_SOUNDTRACK | IDM_SEALSOUNDTRACK | `babyseal.mid` |
| FIRE_SOUNDTRACK | IDM_FIRESOUNDTRACK | `fire.mid` |
| HIVE_SOUNDTRACK | IDM_HIVESOUNDTRACK | `hive.mid` |
| KILL_SOUNDTRACK | IDM_KILLSOUNDTRACK | `kkkill.mid` |
| ZEEPEEG_SOUNDTRACK | IDM_ZEEPEEGSOUNDTRACK | `zeepeeg.mid` |
| NIGHTSKY_SOUNDTRACK | IDM_NIGHTSKYSOUNDTRACK | `nightsky.mid` |
| SWEETDARK_SOUNDTRACK | IDM_SWEETDARKSOUNDTRACK | `sweetdar.mid` |
| NEWSONG_SOUNDTRACK | IDM_NEWSONGSOUNDTRACK | `newsong.mid` |
| (disabled) TERRAEXM | IDM_TERRAEXMSOUNDTRACK | `terraexm.mid` |

Style mapping (`cmn/game_style.cpp`):
- `Fire` -> FIRE, `Hive` -> HIVE, `Seal` -> SEAL, `Kill` -> KILL, others -> SOUND_RANDOM.

MIDI playback on Linux: SDL_mixer with Timidity/FluidSynth, or convert to OGG.
Install `timidity` + freepats or `fluidsynth` for now; OGG conversion is future work.
