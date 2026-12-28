#pragma once
// The editor's music and sound player (docs/editor/editor.md, "Audio"): panels over the audio
// service (audio.h), shared by the studio's Audio tab (library, player, mixer, voices) and Quick Edit's
// compact Audio player panel (the player and the bus volumes).
#include <string>

namespace dangine {

void audioLibraryPanel();            // the files under assets/sounds and assets/music: filter, pick, double click plays
void audioPlayerPanel(bool compact); // the picked file: play / pause / stop, seek (music), loop, volume, pitch, bus
void audioMixerPanel(bool compact);  // the bus volumes (the snd_* cvars) and mutes; the backend (not compact)
void audioVoicesPanel();             // the music and the sounds playing, each with a stop button

const std::string& audioPicked();    // the file the player has ("" none)
void pickAudio(const std::string& name);
// ed_audio [name]: pick a file in the player (MCP), and the player's state.
void registerAudioPlayerCommands();

} // namespace dangine
