#pragma once
// The editor's music and sound player (docs/editor/editor.md, "Audio"): panels over the audio
// service (audio.h), shared by the studio's Audio tab (library, player, mixer, voices) and Quick Edit's
// compact Audio player panel (the player and the bus volumes).
#include <string>

namespace dangine {

void audioLibraryPanel();            // the files under assets/sounds and assets/music: filter, pick, double click plays
void audioPlayerPanel(bool compact); // the picked file: previous / play / pause / stop / next, shuffle, loop mode, seek (music), volume, pitch, bus
void audioMixerPanel(bool compact);  // the bus volumes and mutes of the face's own mix (compact: Quick Edit's); the backend (not compact)
void audioVoicesPanel();             // the music and the sounds playing, each with a stop button

// Who has the music: the studio its own (its track, playing or not, saved in editor_settings.json:
// entering the studio plays only if it was playing when left). In play and Quick Edit the game's:
// the player shows what plays, and using it changes the game's music, in play too (the game's music
// players hold still) until its "Game's music" button hands it back.
void audioPlayerUpdate();               // every frame, in play too: follows the game's track; at a track's end the loop mode's next
void audioPlayerSetStudio(bool on);     // the editor entering (true) or leaving the studio

// The mixes (audio.h): Quick Edit and the studio each have their own, independent of the game's and of
// each other, saved in editor_settings.json ("mix_quick", "mix_studio") as they change. Every frame the
// editor makes the face showing the active mix: Quick Edit's, the studio's, or in play the game's.
inline constexpr const char* kQuickMix = "quick";
inline constexpr const char* kStudioMix = "studio";
void useEditorMix(bool editing, bool studio);

const std::string& audioPicked();    // the file the player has ("" none)
void pickAudio(const std::string& name);
// ed_audio [name]: pick a file in the player (MCP), and the player's state.
void registerAudioPlayerCommands();

} // namespace dangine
