// The sandbox's MCP tools: its fields in the engine's tools (dangine/scene_tools.h) and player_attack.
#include "sandbox_tools.h"

#include "systems.h"
#include "weapons.h"

#include <dangine/devtools.h>
#include <dangine/scene_tools.h>

#include <nlohmann/json.hpp>

using nlohmann::json;

namespace {
dangine::ToolReply ok(const json& j) { return {j.dump(2), false}; }
} // namespace

void registerSandboxTools(dangine::Player& player, GameContext& ctx) {
    using dangine::ToolSpec;
    GameContext* c = &ctx;
    dangine::SceneToolHooks hooks;
    hooks.describe = [](const dangine::Scene& scene, dangine::EntityId e, json& j) { // hp, AI state, pickup
        if (const Health* h = scene.registry.get<Health>(e)) j["hp"] = h->hp;
        if (const Brain* b = scene.registry.get<Brain>(e)) j["state"] = brainStateName(b->state);
        if (const Pickup* pk = scene.registry.get<Pickup>(e)) j["pickup"] = pk->item;
    };
    hooks.player = [](const dangine::Scene& scene, json& j) {
        const Inventory* inv = scene.registry.get<Inventory>(scene.playerEntity);
        const Health* hp = scene.registry.get<Health>(scene.playerEntity);
        j = {{"hp", hp ? hp->hp : 0.0f}, {"gems", inv ? inv->gems : 0}};
    };
    hooks.probed = [](const dangine::Scene& scene, dangine::EntityId e, json& hit) { // a gallery exhibit: its label
        if (const Exhibit* x = scene.registry.get<Exhibit>(e)) hit["exhibit"] = x->label;
    };
    dangine::registerSceneTools(player, ctx.scene, std::move(hooks));

    dangine::addTool(ToolSpec{
        "player_attack",
        "Swing at whatever is in front of the player within reach (same as pressing F). Returns what was hit.",
        R"json({"type":"object","properties":{}})json", true, [c](std::string_view) {
            const dangine::EntityId hit = playerAttack(*c, 0, true);
            if (hit == dangine::kNoEntity) return ok({{"hit", nullptr}});
            const Health* h = c->scene.registry.get<Health>(hit);
            return ok({{"hit", c->scene.registry.get<dangine::Name>(hit)->kind}, {"id", hit}, {"hp_left", h ? h->hp : 0.0f}});
        }});
}
