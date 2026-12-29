#pragma once
// A small frame-time graph for editor panels (as the engine's debug overlay shows, F1): the fps and
// frame times over the last frames, from ImGui's frame clock. Each graph keeps its own history, by
// its id. For benchmarking heavy work in a workspace (the Effects tab's Performance panel).
#include <imgui.h>

namespace dangine {

struct FrameGraphStats {
    float fps = 0.0f, averageMs = 0.0f, maximumMs = 0.0f; // over the history
};

// Records this frame (once a frame per id) and draws the fps line and the graph, `size` (0 x: the
// panel's width). `ceilingMs` is the graph's top (33: 30 fps).
FrameGraphStats frameGraph(const char* id, ImVec2 size = {0.0f, 48.0f}, float ceilingMs = 33.0f);

} // namespace dangine
