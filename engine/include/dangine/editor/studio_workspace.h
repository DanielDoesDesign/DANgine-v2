#pragma once
// The studio's workspaces (docs/design/STUDIO.md): helpers for a tab's own dock space, and the hook
// an opt-in module fills to give the studio its Effects tab (dangine_particles_editor does), so the
// editor links no module.
//
//   setStudioEffects({.workspace = [](ImGuiViewport* vp, Renderer* r) { ... }, .hint = "Effects: ..."});
#include <functional>
#include <string>

struct ImGuiViewport;
typedef unsigned int ImGuiID;
typedef int ImGuiWindowFlags;

namespace dangine {

class Renderer;

// A workspace's panel: docked, no close button (the tab owns its panels).
void studioPanel(const char* name, const std::function<void()>& body, ImGuiWindowFlags flags = 0);
// The dock space of a tab over `vp`; `build` lays it out the first time (a layout from editor_layout.ini
// stays). `checked` is the caller's flag (a static), set after the first call.
ImGuiID studioDock(ImGuiViewport* vp, const char* id, bool& checked, const std::function<void(ImGuiID)>& build);

struct StudioEffects {
    std::function<void(ImGuiViewport* vp, Renderer* renderer)> workspace; // the tab's panels, each frame it shows
    // The tab's sub-viewports (its preview), each frame it shows: called during the frame's render, before the
    // panels (ImGui), so a panel shows what this drew (Renderer::beginSubViewport).
    std::function<void(Renderer& renderer)> render;
    std::string hint;                                                    // the studio's hint bar on the tab
    std::function<std::string()> describe;                               // its state, for MCP (ed_effects)
};
void setStudioEffects(StudioEffects effects);
const StudioEffects* studioEffects(); // null: no module registered one

} // namespace dangine
