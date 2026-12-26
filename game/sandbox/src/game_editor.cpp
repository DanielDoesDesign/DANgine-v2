#include "game_editor.h"

#include "components.h"
#include "entity_params.h"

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
    dangine::addEditModeOverride("sb_god", "ed_god", true, "God mode", "Nothing hurts you while editing (the game's own setting comes back on Play).");
    dangine::addEditModeOverride("sb_freeze_ai", "ed_freeze_ai", true, "Freeze monsters",
                        "Monsters stand still and do not attack while editing (with the world running).");
}
