#pragma once
// RmlUi's system and render interfaces on the engine: the clock and log, and geometry drawn with
// Renderer::drawTriangles on the current UI layer (RmlUi's premultiplied colours made straight).
#include <dangine/renderer.h>

#include <RmlUi/Core/RenderInterface.h>
#include <RmlUi/Core/SystemInterface.h>

#include <string>
#include <vector>

namespace dangine::ui {

class PanelManager;
// The panel managers alive (the console's ui_panels and ui_reload go through them).
std::vector<PanelManager*>& liveManagers();

// Starts RmlUi once (its interfaces set, then Rml::Initialise); later calls do nothing.
void ensureRmlUi();
// RmlUi was shut down (at exit): a panel manager still alive then leaves its context alone.
bool rmlShutDown();
// The canvas RmlUi draws on during a context's Render (set around it; nullptr after).
void setRenderTarget(const Canvas2D* canvas);
// RmlUi's pixels to the UI layer's during a context's Render (1: the same; a high-resolution panel's
// 1 / density).
void setRenderScale(float scale);
// Loads a font face once per path (Rml::LoadFontFace); false if it cannot.
bool ensureFont(const std::string& path);

} // namespace dangine::ui
