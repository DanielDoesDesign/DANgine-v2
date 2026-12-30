# Audio (`dangine/audio.h`)

Audio is a service (`services.md`) with swappable backends. The API is the engine's; a backend makes
the sound. The plan and the library options are in `docs/design/AUDIO.md`.

There are three backends in the core:

- **`miniaudio`** (the default): the real sound (below).
- **`null`:** plays nothing.
- **`simulated`** (hidden and scripted runs, the tests): silent, but voices and music run on a clock as a real backend's
  would. Lengths come from the file (WAV headers; 1 s when unknown), so the tools and tests see
  sounds play, loop, fade and end.

Another library could come as an engine module (opt-in, for any game) that
`registerBackend<AudioService>` under a name. The cvar `snd_backend` picks one at runtime: the service locator swaps it live (the old
backend hands over its settings and what plays), so no restart is needed.

**Engine settings (F12 > Settings > Audio).** The backend (the ones registered), what is running
(amber when the chosen one did not start and the service fell back), and the four bus volumes.
`snd_backend` and the volumes are kept in `engine_settings.json` between runs. Hidden runs (tests)
ignore the saved backend and stay silent.

**Every game's settings (its pause or title menu > Settings > Audio).** Master volume, Music, Effects
and Interface: the same `snd_*` cvars, from `registerSettings` (`scene/settings.h`), kept in the game's
`settings.json`. A game gets them without adding a line.

## miniaudio

The real backend, on [miniaudio](https://miniaud.io) (vcpkg `miniaudio`, header-only, public
domain / MIT-0), in the engine core (`audio/miniaudio_audio.cpp`). Every game has it; none opts in.

- **Which backend runs.** `snd_backend` defaults to `miniaudio`. Hidden runs (`--hidden`, the test
  windows) and scripted runs (`--script`) use `simulated` instead and stay silent, unless
  `+snd_backend miniaudio` is given. With no audio device, miniaudio does not start and the service
  falls back (the Audio page shows it in amber).
- **The fallback.** Other audio libraries come as engine modules, opt-in for any game. When a module's
  backend is chosen but will not start, the service falls back to miniaudio; with miniaudio down too,
  to the silent `simulated`.
- **Off the game's frame.**
  - Mixing runs on miniaudio's own audio thread.
  - Files load on its resource manager's thread. A sound effect is decoded once and kept for the next
    play; music is streamed a page at a time.
  - The frame only sets volumes and reads cursors.
- **Buses.**
  - Music, SFX and UI are miniaudio sound groups. The master is the engine's own volume.
  - A muted bus is volume 0.
- **3D sounds** (`PlayParams::position`):
  - spatialised from the listener (`setListener`);
  - inverse distance, as Godot's `AudioStreamPlayer3D`: full volume within `minDistance` (default
    10 m, Godot's `unit_size`), then `min / distance`; the fall stops at `maxDistance` (0: never).

  2D sounds skip spatialisation.
- **Music.**
  - One streamed sound.
  - Fades are a volume ramp each frame, as the simulated backend's are, so the tools read the same state.
  - Seeking goes to the sample.
  - A track's length is read from its header (the library's); miniaudio is asked only when that is unknown.
- **Formats.** WAV, MP3 and FLAC. OGG would need stb_vorbis, which is not built in.

## The API

```cpp
AudioService& a = audio();
VoiceId v = a.play("disc_shoot", {.bus = Bus::Sfx, .volume = 0.8f, .pitch = 1.05f, .position = muzzle});
a.setPitch(v, 0.9f);   // also stop, setPaused, setVolume, setPosition; voices() lists them
a.playMusic("music/Misc/theme.mp3", 1.0f, true); // a 1 s fade in, looping; one track at a time
a.pauseMusic(true);    // also seekMusic(s), stopMusic(fadeOut); music() gives track, position, length, fade
a.setBusVolume(Bus::Music, 0.5f);
a.setBusMuted(Bus::Sfx, true);
a.setListener(cameraPos, forward, up);
```

- **Names.** A sound or track is named by its path under `assets/` (`sounds/disc_shoot.wav`), or by
  its stem alone when that is unique (`disc_shoot`).
- **Buses.** Master, Music, SFX and UI, each with a volume and a mute. `heardVolume(bus)` is the
  bus's volume times the master's. The service keeps the buses itself, so a backend swap keeps them;
  the music carries on where it was, and the sounds end.
- **The listener** (where sound is heard from). The game host runs `audioListenerSystem` each frame,
  after the scene is drawn:
  - it is placed at the first entity carrying the `AudioListener` component, else at the drawn camera
    (Godot's way, and the Squadfare source's: it had no `AudioListener3D`);
  - with `cameraFacing` (the default) it is turned as the camera, so left and right on screen are left
    and right in the ears.

  Squadfare puts one on a child of the player, `audio_listener`, 1.5 m up. The service keeps the
  listener (`listener()`), so a backend swap keeps it. Watches: `snd_listener_x/y/z`.
- **The library.** `audioAssets()` lists every WAV, MP3, OGG and FLAC under `assets/sounds` and
  `assets/music`, from the source tree when the game set one (as the data tables). Each entry has its
  name, path, format, size, and, for WAV, its length, channels and rate. `refreshAudioAssets()` reads
  the folders again; `findAudioAsset(name)` finds one. `addAudioFile(path)` makes a file outside the assets playable by its path (the studio's watched folders): kept apart, not in `audioAssets()`.

## Sound events, emitters and music players (`dangine/sound.h`)

The game names its sounds; the engine plays them. All of it is engine core.

- **Sound events** are the rows of the data table `sounds` (`assets/data/sounds.csv`), so the studio's
  Tables tab edits them live. Columns:
  - `id`: the name the game plays it by;
  - `files`: one or more sounds, `;` between, one picked at random each play;
  - `bus`: `master`, `music`, `sfx` (default) or `ui`;
  - `volume_db`: its volume in dB;
  - `pitch`, `pitch_jitter`: each play's pitch is `pitch + random(0..pitch_jitter)`, the source's
    `pitch_scale = base + randf() * jitter`;
  - `min_distance`, `max_distance`: as `PlayParams`.

  An event with no files plays nothing, but its trigger still counts (`snd_events`). Use
  `playSoundEvent(id, at, volumeDb)` for a one-shot (2D, or 3D at `at`), and `findSoundEvent(id)`.
- **`SoundEmitter`** (a component, Godot's `AudioStreamPlayer3D`): an entity's sounds.
  - `emitSound(scene, e, event, volumeDb)` plays one at the entity's world position, adding the
    component when it has none.
  - One voice at a time: a new play cuts the last, as Godot's `max_polyphony` 1.
  - `soundEmitterSystem` moves each playing voice with its entity every frame, and plays `autoplay`
    emitters once. A sound still playing when its entity goes stays where it was.
  - `positional` false: heard 2D.
- **`MusicPlayer`** (a component): the music a scene wants.
  - The present player with the highest `priority` plays its event's files. One file loops. Several
    are a playlist, played in order (or `shuffle`, never the same track twice running), back to the
    first after the last.
  - A player that loses the music to a higher one keeps its track and place, and resumes there when it
    wins again: a pause track over a level's playlist.
  - A scene with no player leaves the music as it is, so a loading screen keeps the menu's. An empty
    event stops it.
  - `musicPlayerSystem` runs every frame on the current scene (for a paused state, the level's
    beneath it). `fade`: seconds to fade in.

The game host runs both systems after `audioListenerSystem`.

## Mixes

Each face that plays sound has its own mix, independent of the others. A mix is the four bus volumes
and mutes under a name (`audio.h`: `Mix`, `mix(name)`, `useMix(name)`, `activeMix()`). The buses play
the active mix, applied each frame; switching mixes changes only the volumes, so the music goes on.

| Mix | Who sets it | Active | Saved in |
|---|---|---|---|
| `game` (`kGameMix`) | the game's settings (Squadfare's settings panel), the F12 menu's volumes, the `snd_*` cvars | in play, and whenever no tool shows | the player's `settings.json` (`settings.h`) |
| `quick` | Quick Edit's audio panel | while Quick Edit is open | `editor_settings.json` (`mix_quick`) |
| `studio` | the studio's Assets tab, Mixer | while the studio is open | `editor_settings.json` (`mix_studio`) |

The editor switches them every frame (`useEditorMix`, `editor/audio_player.h`).

## Cvars, commands, watches

- **Cvars:**
  - `snd_backend`: the backend in use (default `simulated`);
  - `snd_master`, `snd_music`, `snd_sfx`, `snd_ui`: the game's mix, 0..1. They are saved with the
    player's settings; Quick Edit and the studio play their own mixes over them.
- **Commands:**
  - `snd_backends`: the backends there are;
  - `snd_list [filter]`: the library;
  - `snd_play <sound> [bus] [volume] [pitch] [loop]`: play a sound;
  - `snd_stop [voice|all]`: stop one sound, or all of them;
  - `snd_music <track> [fade] | stop [fade] | pause | resume | seek <s>`: the music;
  - `snd_voices`: buses, music and voices;
  - `snd_events [filter]`: the sound events, with how often each has played;
  - `snd_event <id> [x y z]`: play a sound event, 2D or at a point.
- **Watches:**
  - `snd_voices`: voices playing;
  - `snd_music_pos`: the music's position;
  - `snd_music_playing`: 1 while music plays;
  - `snd_listener_x`, `snd_listener_y`, `snd_listener_z`: where sound is heard from;
  - `snd_emitters`: SoundEmitters whose sound is playing;
  - `snd_events_played`: sound events played since start.

## The tools

- **The studio's Assets tab:** sounds listed with the other assets (watched folders too), the player in its View, the studio's mix and the live voices in its Mixer.
- **Quick Edit:** a compact player panel with Quick Edit's mix.

See `docs/editor/editor.md`.
