# Audio: a service with swappable backends, and the studio's player

Status: **steps 1 to 5 done** (branch `effects`). The API, the tools and the real backend are in:
**miniaudio** (step 5), engine core and the default, with the silent `null` and `simulated` backends
beside it for the tests.

## Decisions (the user, 2026-12-28)

- **A service locator at the engine's start** (`dangine/services.h`): services are reached through
  it and swapped behind it. Audio is its first service. `console()`, `cvars()`, `input()` and `jobs()`
  stay as they are for now, and can move in later one at a time.
- **Audio is engine core:** the `AudioService` API plus the `null` and `simulated` backends, so every
  game has a working audio API. miniaudio joined the core too (2026-12-29): every game gets real sound
  by default, and its own Audio volumes in its settings menu. Other libraries could still come as engine
  modules (opt-in, for any game) that register a backend by name.
- **The studio gets an Audio tab** (a workspace like Tables and Effects): the library of sounds and
  music, a player, the bus mixer, the live voices.
- **Quick Edit gets a compact player panel:** pick a track or a sound, play / pause / stop, the bus
  volumes. The browser and the mixer stay in the studio.

## Steps

1. **The service locator (engine core).** `services()`: provide a service by its interface, get it
   (never null: a null backend stands in), backends registered by name and swapped at runtime (the
   new one takes over the old one's state), updated each frame, stopped in reverse order at exit.
   Command `services`. Engine tests. Status: done (`docs/engine/services.md`).
2. **The audio service (engine core).** `dangine/audio.h`: sounds (play with a bus, volume, pitch,
   loop, an optional position; voices stopped, paused, changed), music (play with a fade, pause,
   seek, its position and length), the listener, buses Master / Music / SFX / UI (volume, mute; kept
   across a swap). The library: every file under `assets/sounds` and `assets/music` (WAV, MP3, OGG,
   FLAC), WAV lengths read from the header. Backends `null` and `simulated`; cvars `snd_backend`,
   `snd_master`, `snd_music`, `snd_sfx`, `snd_ui`; commands `snd_backends`, `snd_list`, `snd_play`,
   `snd_stop`, `snd_music`, `snd_voices`; watches `snd_voices`, `snd_music_pos`. Engine tests.
   Status: done (`docs/engine/audio.md`).
3. **The studio's Audio tab (editor).** Library (filter, sounds / music), Player (transport, seek,
   loop, volume, pitch, bus), Mixer (bus volumes and mutes, the backend), Voices (live, stop).
   Checked over MCP. Status: done (play, pause, seek to 113 of 227 s, the Music bus cvar). MP3
   lengths are read from the frame headers too (Xing / Info frame counts, else the bitrate).
4. **Quick Edit's player panel (editor).** The same player, compact, with the bus volumes. Status:
   done (`ed_quick audio 1`; played a track from it over MCP).

5. **The real backend: miniaudio (engine core).** The user asked for an audio library on 2026-12-29.
   miniaudio was the recommendation below. It began as the opt-in module `dangine_miniaudio`; the same
   day it moved into the engine core (`engine/src/audio/miniaudio_audio.cpp`) and became the default
   `snd_backend`, so no game has to opt in. Hidden and scripted runs stay on `simulated`. Every game's
   settings menu has an Audio group (master, music, effects, interface). Checked over MCP with the master at 0:
   - a 48 kHz device;
   - voices on miniaudio's cursor, ending on their own;
   - music playing, seeking to 113 s and holding while paused;
   - swaps to `simulated` and back.

   Status: done (`docs/engine/audio.md`).

6. **The listener (engine core; the game places it).** The `AudioListener` component and
   `audioListenerSystem`, as described in `docs/engine/audio.md`. Squadfare's player carries one on a
   child. The source heard from its camera. Checked over MCP: the listener stays 1.5 m over the player
   as they walk. Status: done.

7. **Sounds in the game (engine core; Squadfare triggers them).** The user, 2026-12-29: a spatial
   sound emitter component for entities, the source's trigger conditions, and the sound and music
   components on the engine side.
   - **Engine:** sound events (the `sounds` data table), the `SoundEmitter` and `MusicPlayer`
     components and their systems (`docs/engine/audio.md`). Attenuation is now Godot's: inverse
     distance from 10 m.
   - **The combat module:** `onImpact` now reports a `combat::Impact`: the projectile, whether it
     bounced, the bounce's impulse, and its age.
   - **Squadfare** (`combat/combat_sounds.h`, `scenes/scene_music.h`; values from the source's scenes
     in `sounds.csv`):
     - gunshots: `<gun id>_fire` on every shot, from a `gun_sound` child of the shooter;
     - grenade bounces: impulse over 0.5, at most one per 0.1 s, at lerp(−18, −4) dB;
     - explosions, by the explosion's name;
     - music: the menu track, the gameplay playlist (built with each level), and the pause track over
       it.

     The source's laser, mortar, plasma and shotgun had no sound file: their events have none.
   - Checked over MCP with miniaudio and the master at 0:
     - menu music;
     - the playlist from track 01 in the Gym, moving to 02 when a track ends;
     - pause plays its own track, and resuming goes on at the same second;
     - disc shots at −10 dB with a jittered pitch;
     - a grenade's launch, bounces and explosion counted (`snd_events`).

   Status: done.

Later:
- the settings screen's volume slider on `snd_master`;
- the source's UI sounds (`UISoundRouter`);
- stopping the music at game over (the source's GAME_OVER);
- the 11 sfx_database ids, which the source never plays by id.

## What the source does (what audio has to cover)

- 3D sound at a position (`AudioStreamPlayer3D`): gunshots, explosions, grenade bounces, with a small
  random pitch (`pitch_scale = 0.95 + randf() * 0.1`).
- 2D sound: UI clicks, a pool of SFX players (`SFXPool`, 7 voices, take a free one).
- Buses: Master / SFX / Music with volumes set from the settings screen (`AudioServer.get_bus_index`).
- A music player (the `ui_music_player` key, M), and a sound picker for dev (N).
- Files: 15 `.wav` (sound effects) and 42 `.mp3` (music: the NylonBomb tracks, dev only).

## The options (for the real backend, later)

| Library | Licence | What it gives | Fit | Against |
|---|---|---|---|---|
| **miniaudio** | public domain / MIT-0, single header | Device I/O, a node-graph mixer (sound groups for buses), 3D spatialisation (position, attenuation, doppler), pitch, streaming; decodes WAV, FLAC and MP3 out of the box (Vorbis via stb_vorbis) | Covers everything above in one file. In vcpkg (`miniaudio`). Works on Windows ARM64 (WASAPI). The plan already named it as the likely choice | Its API is big (low level and high level side by side); we wrap it in a small engine `audio.h` |
| **SDL3_mixer** | zlib | Channels, music streams, many decoders (via its codec libraries), on the SDL we already use | No new platform layer; easy | 3D positioning is only panning and distance by hand; no buses (groups are channel tags); SDL3_mixer 3.x is new and its API still settling |
| **SoLoud** | zlib | A game-oriented engine: voices, buses, 3D audio, filters (echo, low pass), voice limits, speech synthesis | Buses and 3D are built in, close to Godot's model | Development has slowed; vcpkg port exists but lags; MP3 needs an extra decoder |
| **OpenAL Soft** | LGPL | Full 3D (HRTF, EFX reverb), the classic game API | Best 3D quality | LGPL (dynamic link), no decoding (add dr_libs / stb_vorbis), no mixer or buses: we would write those |
| **FMOD** (or Wwise) | proprietary; free tier for small indie budgets | Authoring tool, events, live mixing, everything | Industry standard | Proprietary licence and SDK download, outside vcpkg; heavy for this scale and against the stack's open-source rule of thumb |

## Recommendation

**miniaudio**, behind the engine's audio service (it ended up in the core, the default backend): a
sound bank by name from a CSV (`sounds.csv`: file, bus, volume, pitch jitter, 3D range), buses
Master / SFX / Music / UI as miniaudio sound groups, `playSound(name, position)` and
`playMusic(track)`, the listener from the active camera, the bus volumes as cvars on the settings
screen. Squadfare would then register what each event sounds like (a hit, a shot, a bounce),
the way it already does for particles.

Second choice: SDL3_mixer, if you would rather add nothing beyond SDL. You would give up real 3D
and buses.

Decided: miniaudio, in the engine core.
