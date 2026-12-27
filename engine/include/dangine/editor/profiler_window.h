#pragma once
// The Profiler window (the editor's; the measuring is the engine's, dangine/profiler.h): the frame
// times as a graph against the 60 fps budget, and the zones of the average or of one frame. Click a
// bar to hold that frame; Live goes back. One window for Quick Edit and the studio, shown while the
// cvar prof_window is 1, in play too (Quick Edit: Settings > View > Profiler; the studio: View >
// Profiler; the console; +prof_window 1 on the command line). Showing it turns the profiler on.
namespace dangine {

void registerProfilerWindow(); // the prof_window cvar; once, when the editor attaches
void profilerWindow();         // each frame, editing or not

} // namespace dangine
