#pragma once
// The RmlUi backend for dangine_ui (docs/engine/ui.md): registers "rmlui" with the backends
// (ui/backend.h). Each panel becomes an RML document whose style sheet comes from the theme; RmlUi
// lays it out (flexbox), renders its fonts with FreeType (the theme's TTF) and draws through the
// renderer's 2D triangles on the current UI layer.
namespace dangine::ui_rmlui {

// Offers "rmlui" to ui::makeBackend (once, in the game's init). RmlUi starts with the first backend made.
void registerBackend();

} // namespace dangine::ui_rmlui
