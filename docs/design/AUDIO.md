# Audio: library options (for the user to pick)

Status: **options only, nothing built.** The interview parked audio (port/DECISIONS.md, Q45). The
port needs it eventually, and it touches the engine (a mixer is generic), so this lists the options
and leaves the choice to you.

## What the source does (what audio has to cover)

- 3D sound at a position (`AudioStreamPlayer3D`): gunshots, explosions, grenade bounces, with a small
  random pitch (`pitch_scale = 0.95 + randf() * 0.1`).
- 2D sound: UI clicks, a pool of SFX players (`SFXPool`, 7 voices, take a free one).
- Buses: Master / SFX / Music with volumes set from the settings screen (`AudioServer.get_bus_index`).
- A music player (the `ui_music_player` key, M), and a sound picker for dev (N).
- Files: 15 `.wav` (sound effects) and 42 `.mp3` (music: the NylonBomb tracks, dev only).

## The options

| Library | Licence | What it gives | Fit | Against |
|---|---|---|---|---|
| **miniaudio** | public domain / MIT-0, single header | Device I/O, a node-graph mixer (sound groups for buses), 3D spatialisation (position, attenuation, doppler), pitch, streaming; decodes WAV, FLAC and MP3 out of the box (Vorbis via stb_vorbis) | Covers everything above in one file. In vcpkg (`miniaudio`). Works on Windows ARM64 (WASAPI). The plan already named it as the likely choice | Its API is big (low level and high level side by side); we wrap it in a small engine `audio.h` |
| **SDL3_mixer** | zlib | Channels, music streams, many decoders (via its codec libraries), on the SDL we already use | No new platform layer; easy | 3D positioning is only panning and distance by hand; no buses (groups are channel tags); SDL3_mixer 3.x is new and its API still settling |
| **SoLoud** | zlib | A game-oriented engine: voices, buses, 3D audio, filters (echo, low pass), voice limits, speech synthesis | Buses and 3D are built in, close to Godot's model | Development has slowed; vcpkg port exists but lags; MP3 needs an extra decoder |
| **OpenAL Soft** | LGPL | Full 3D (HRTF, EFX reverb), the classic game API | Best 3D quality | LGPL (dynamic link), no decoding (add dr_libs / stb_vorbis), no mixer or buses: we would write those |
| **FMOD** (or Wwise) | proprietary; free tier for small indie budgets | Authoring tool, events, live mixing, everything | Industry standard | Proprietary licence and SDK download, outside vcpkg; heavy for this scale and against the stack's open-source rule of thumb |

## Recommendation

**miniaudio**, behind a small engine module (`dangine_audio`, opt-in like the other modules): a
sound bank by name from a CSV (`sounds.csv`: file, bus, volume, pitch jitter, 3D range), buses
Master / SFX / Music / UI as miniaudio sound groups, `playSound(name, position)` and
`playMusic(track)`, the listener from the active camera, the bus volumes as cvars on the settings
screen. Squadfare would then register what each event sounds like (a hit, a shot, a bounce),
the way it already does for particles.

Second choice: SDL3_mixer, if you would rather add nothing beyond SDL. You would give up real 3D
and buses.

To decide: the library, and whether audio is an engine module (the recommendation) or game code.
