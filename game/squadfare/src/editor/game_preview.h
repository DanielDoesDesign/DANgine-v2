#pragma once
// A tab's live game preview: the pattern the studio's Playground tab set (docs/editor/editor.md). The
// game runs in the tab's own tool level (test_box: a black floor, game type none) and shows as a
// square view with Play / Stop; its settings pick what stands in it (sf_subject: the player, nothing, a
// mob with no brain), the zoom and the view's size, and the aim toggles. Each tab has its own,
// kept in editor_settings.json under its key ("playground", "weapons", "agents").
//
//   setStudioWorkspace("Agents", {..., .game = previewStudioGame("agents")});
//   studioPanel("Game###ag_game", [] { previewGamePanel("agents"); }, kPreviewFlags);
//   studioPanel("Agent###ag_own", [] { previewSettings("agents"); });
#include <dangine/editor/studio_workspace.h>

#include <imgui.h>

#include <string>

namespace squadfare {

// The flags a panel holding the game view wants (no scrolling over the game).
inline constexpr ImGuiWindowFlags kPreviewFlags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

// The square game view, centred in what is left of the panel; a Launch button instead while the
// running game is not this tab's (a tab whose game starts on its button).
void previewGamePanel(const char* key);
// Its settings: the subject, the zoom, the size, the aim toggles.
void previewSettings(const char* key);
// The tab's game: its level straight in, playing at once, no HUD, its zoom and subject at each start.
// onButton: it starts from the panel's Launch button, not as the tab shows (Weapons, Agents).
dangine::StudioGame previewStudioGame(const char* key, bool onButton = false);
// What stands in the tab's game (sf_subject: player, nothing, a mob archetype), and swapping it: saved
// with the tab, swapped in its running level (no reload), read by the next start.
const std::string& previewSubject(const char* key);
void previewSetSubject(const char* key, const std::string& id);
// For the tab's describe: "level test_box, subject player, zoom 0.00, size 0.50".
std::string previewDescribe(const char* key);
// The preview's level.
const char* previewLevel();

} // namespace squadfare
