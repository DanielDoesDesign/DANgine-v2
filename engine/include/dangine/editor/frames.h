#pragma once
// Frames on request. The studio idles while nothing moves: with the 3D view unfocused (another tab, a
// click on a panel) the engine waits up to 0.1 s for input before each frame (Editor::paused,
// EditorHost::idleWaitSeconds). A panel that animates on its own, with no input, asks for frames while
// it does: the asset viewer's playing clip or spinning model, the particle preview while it simulates,
// the Profiler window while it shows. Everything else (the Tables, UI and Audio tabs, a still panel)
// keeps idling.
namespace dangine::editor {

// Called during the frame's ImGui: the next frame comes without waiting for input.
void keepFramesComing();
// Whether a panel asked during the last drawn frame.
bool framesWanted();

} // namespace dangine::editor
