#include "game_editor.h"

#include "components.h"
#include "entity_params.h"

dangine::EditorHooks sandboxEditorHooks() {
    dangine::EditorHooks hooks;
    hooks.mark = [](const dangine::Registry& reg, dangine::Entity e) {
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
    dangine::addEditorSetting("Editor", {"sb_mouse_sens", "Look speed", K::Float, 0.001f, 0.012f, "%.4f", "Mouse look in the 3D view (the editor's own; the game keeps its)."});
    dangine::addEditorSetting("Editor", {"sb_fov", "Field of view", K::Float, 60.0f, 110.0f, "%.0f deg", "The 3D view's vertical field of view."});
    dangine::addEditModeOverride("sb_god", "ed_god", true, "God mode", "Nothing hurts you while editing (the game's own setting comes back on Play).");
    dangine::addEditModeOverride("sb_freeze_ai", "ed_freeze_ai", true, "Freeze monsters",
                        "Monsters stand still and do not attack while editing (with the world running).");
}
