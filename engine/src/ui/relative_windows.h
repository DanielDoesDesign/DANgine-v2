#pragma once
// Floating ImGui windows kept where they were as fractions of the game window, not pixels: the
// layout file (the engine's ImGui ini) gets a [RelativeWindow] entry per window, x / y / w / h as
// parts of the window's size. A window takes its saved fractions when it first appears, and every
// floating window keeps its fractions when the game window changes size. Docked windows follow
// their dock; windows that place themselves (no move, no saved settings) are left alone.
namespace dangine::relwin {

// After ImGui::CreateContext, before the first frame (the ini is read on the first NewFrame).
void install();

} // namespace dangine::relwin
