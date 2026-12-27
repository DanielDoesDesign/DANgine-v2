#pragma once
// RmlUi's system and render interfaces on the engine: the clock and log, and geometry drawn with
// Renderer::drawTriangles on the current UI layer (RmlUi's premultiplied colours made straight).
#include <dangine/renderer.h>

#include <RmlUi/Core/RenderInterface.h>
#include <RmlUi/Core/SystemInterface.h>

#include <string>

namespace dangine::ui_rmlui {

// Starts RmlUi once (its interfaces set, then Rml::Initialise); later calls do nothing.
void ensureRmlUi();
// The renderer RmlUi draws on during a context's Render (set around it).
void setRenderTarget(Renderer* renderer);
// Loads a font face once per path (Rml::LoadFontFace); false if it cannot.
bool ensureFont(const std::string& path);

} // namespace dangine::ui_rmlui
