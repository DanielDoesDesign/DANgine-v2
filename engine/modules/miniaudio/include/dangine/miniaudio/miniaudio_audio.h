#pragma once
// The audio service's real backend on miniaudio (docs/engine/audio.md). Sounds play on miniaudio's
// own audio thread; files load on its resource manager's thread (sound effects decoded once and
// cached, music streamed), so nothing here waits on the disk or the device in the game's frame.
//
// registerMiniaudio() registers the backend "miniaudio" and makes it the one in use, unless the run
// is hidden (a test window: it stays silent on "simulated") or snd_backend was set to another.
// With no audio device, miniaudio does not start and the service stays on the backend it had.

namespace dangine {

void registerMiniaudio();

} // namespace dangine
