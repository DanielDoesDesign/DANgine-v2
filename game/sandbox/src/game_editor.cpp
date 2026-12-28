#include "game_editor.h"

#include "components.h"
#include "entity_params.h"

#include <dangine/cvar.h>

dangine::EditorHooks sandboxEditorHooks() {
    dangine::EditorHooks hooks;
    hooks.mark = [](const dangine::Registry& reg, dangine::EntityId e) {
        if (reg.has<Brain>(e)) return dangine::EditorHooks::Mark::Monster;
        if (reg.has<Pickup>(e)) return dangine::EditorHooks::Mark::Pickup;
        return dangine::EditorHooks::Mark::Plain;
    };
    hooks.properties = [](nlohmann::ordered_json& entry, const dangine::EditContext& ctx) {
        return entry.value("type", "") == "chest" && editLootTable(entry, ctx); // its loot table
    };
    hooks.propertyKeys = {"loot"};
    return hooks;
}

void registerSandboxEditorSettings() {
    using K = dangine::EditorSetting::Kind;
    // The sandbox's own editor settings (moved out of the core editor: they are this game's).
    auto& c = dangine::cvars();
    c.add("ed_animate", "1", "editor (sandbox): animations (item spin, flames, flicker, sky)");
    c.add("ed_freeze_world", "1", "editor (sandbox): the world holds still while editing");
    dangine::addEditorSetting("Editor", {"r_fov", "Field of view", K::Float, 60.0f, 110.0f, "%.0f deg", "The 3D view's vertical field of view."});
    dangine::addEditorSetting("Quick Edit", {"ed_freeze_world", "Freeze the world", K::Toggle, 0, 1, "", "While editing nothing moves: monsters, missiles, the clock. Off: the level runs around you."});
    dangine::addEditorSetting("Display", {"ed_animate", "Animations", K::Toggle, 0, 1, "", "Item spin, flames, flicker and the sky move."});
    // The sandbox's level kinds (dungeons, the overworld): their overlays, drawn by the engine's views.
    dangine::addEditorSetting("Display", {"ed_areas", "Areas", K::Toggle, 0, 1, "", "Dungeon areas and portals: each area's floor outlined in its own colour, portals as white frames (3D and ortho views; the status bar names the area under the cursor)."});
    dangine::addEditorSetting("Display", {"r_show_chunks", "Chunks", K::Toggle, 0, 1, "", "Overworld chunk outlines (where the level has chunks)."});
    dangine::addEditorSetting("Display", {"r_height", "Frame height", K::Int, 120, 720, "%d px", "The 3D view's resolution (rows); lower is chunkier."});
    dangine::addEditModeOverride("sb_god", "ed_god", true, "God mode", "Nothing hurts you while editing (the game's own setting comes back on Play).");
    dangine::addEditModeOverride("sb_freeze_ai", "ed_freeze_ai", true, "Freeze monsters",
                        "Monsters stand still and do not attack while editing (with the world running).");
}
