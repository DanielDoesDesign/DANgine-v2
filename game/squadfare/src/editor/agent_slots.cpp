#include "editor/agent_slots.h"

#include "agents/movement/jetpack.h"
#include "agents/visual/visual_config.h"

#include <dangine/agent.h>
#include <dangine/ai/brain.h>
#include <dangine/ai/navigation.h>
#include <dangine/editor/composition.h>

#include <format>
#include <functional>

namespace squadfare {

using namespace dangine;

namespace {
enum class Kind { Player, AdvancedAI, Kit, BasicEnemy, Other };

// Which of the source's agent types the components say it is (docs/diagrams/source_agent.md,
// section 3): the agent kit (a Jetpack) possessed, with a brain, or with neither; else a mob.
Kind kindOf(const Registry& reg, EntityId e) {
    if (reg.has<Jetpack>(e)) {
        if (reg.has<Brain>(e)) return Kind::AdvancedAI;
        const Controller* c = reg.get<Controller>(e);
        return c && c->kind != "none" && c->kind != "brain" ? Kind::Player : Kind::Kit;
    }
    if (reg.has<Brain>(e) || reg.has<Navigation>(e) || reg.has<VisualConfig>(e)) return Kind::BasicEnemy;
    return Kind::Other;
}

bool kit(Kind k) { return k == Kind::Player || k == Kind::AdvancedAI || k == Kind::Kit; }

// The scene the source puts in a slot for this agent's type (section 3), as a slot note.
using Note = std::function<std::string(const Registry&, EntityId)>;
Note scene(const char* kitScene, const char* mobScene) {
    return [kitScene, mobScene](const Registry& reg, EntityId e) -> std::string {
        const Kind k = kindOf(reg, e);
        return kit(k) ? kitScene : k == Kind::BasicEnemy ? mobScene : "";
    };
}
} // namespace

std::string agentTypeName(const Registry& reg, EntityId e) {
    switch (kindOf(reg, e)) {
    case Kind::Player: return "PlayerAgent (the agent kit, possessed)";
    case Kind::AdvancedAI: return "AdvancedAIAgent (the agent kit, with a brain)";
    case Kind::Kit: return "the agent kit (PlayerAgent's slots), unpossessed, no brain";
    case Kind::BasicEnemy: return "BasicEnemyAgent (the mob kit)";
    default: return "not an agent type";
    }
}

void registerAgentSlots() {
    static bool done = false;
    if (done) return;
    done = true;
    const Note brain = [](const Registry& reg, EntityId e) -> std::string {
        const Kind k = kindOf(reg, e);
        std::string out = k == Kind::AdvancedAI ? "brain_system" : k == Kind::BasicEnemy ? "melee_enemy_brain_system" : "";
        const Controller* c = reg.get<Controller>(e);
        if (!c) return out;
        const Brain* b = reg.get<Brain>(e);
        const std::string who = c->kind == "brain" && b ? "the brain: " + b->type : c->kind;
        return out + (out.empty() ? "" : "; ") + "intent written by " + who;
    };
    const Note visual = [](const Registry& reg, EntityId e) -> std::string {
        const VisualConfig* c = reg.get<VisualConfig>(e);
        if (!c) return "";
        if (c->system == kThreePiece) return "three-piece";
        if (!c->protoMesh.empty()) return "one-piece: model " + c->protoMesh;
        return c->visualId.empty() ? "one-piece: nothing to draw" : "one-piece: sheet " + c->visualId;
    };
    const Note interaction = [](const Registry& reg, EntityId e) -> std::string {
        const Kind k = kindOf(reg, e);
        return k == Kind::Player || k == Kind::Kit ? "player_interaction_system" : "";
    };
    const Note navigation = [](const Registry& reg, EntityId e) -> std::string {
        const Kind k = kindOf(reg, e);
        return k == Kind::AdvancedAI ? "navigation_navmesh" : k == Kind::BasicEnemy ? "navigation_flowfield" : "";
    };
    setCompositionSlots({
        // agent.tscn's slots in its order, then the nodes on every agent, then those its type adds.
        {"Body", {"AgentBody", "ProbedBody", "BodyState", "Occupant", "Hurtbox"}, {0.45f, 0.85f, 0.45f, 1.0f},
         "BodySystemSlot: what it stands and collides with, and where it is hit (BodySystem/Hurtbox)",
         scene("physics_body_system", "simple_body_system")},
        {"Movement", {"Movement", "Mover", "Stamina", "Jetpack", "Wanderer"}, {0.35f, 0.8f, 0.95f, 1.0f},
         "MovementSystemSlot: the rules that turn the intent into moves (run, dodge, jetpack)", scene("player_movement", "mob_movement")},
        {"Perception", {}, {0.7f, 0.5f, 1.0f, 1.0f},
         "PerceptionSystemSlot: TileTracker, TerrainVision, the aggro area (DetectOthers) feeding the brain (not ported as its own parts)",
         scene("player_perception", "mob_perception")},
        {"Weapons", {"GunController", "MeleeAttack"}, {0.95f, 0.4f, 0.35f, 1.0f}, "WeaponSystemSlot: the guns and the melee swing",
         scene("player_weapons", "mob_weapons")},
        {"Interaction", {"AimController", "Collector"}, {1.0f, 0.65f, 0.25f, 1.0f}, "InteractionSystemSlot: the aim spot and the pickup bubble",
         interaction},
        {"Visual",
         {"VisualConfig", "Visual", "PartVisual", "ShownVisual", "Torso", "ProtoMesh", "Sprite8", "SpriteVisual", "BlobShadow", "Tint", "HealthBar"},
         {0.95f, 0.85f, 0.3f, 1.0f},
         "VisualSystemSlot: its look, from its archetype's visual (three-piece, or one-piece: one sheet or one model), and its health bar",
         visual},
        {"Brain", {"Brain", "MeleeEnemyTuning", "StayAwake"}, {1.0f, 0.45f, 0.75f, 1.0f}, "BrainSystemSlot: the AI that writes the intent", brain},
        {"Navigation", {"Navigation"}, {0.3f, 0.9f, 0.7f, 1.0f}, "NavigationSystemSlot: how it finds its way", navigation},
        {"Stats", {"Health"}, {0.55f, 0.7f, 1.0f, 1.0f}, "StatsSystemSlot: health (and speed, mass, stamina in the source)",
         scene("stats_player", "stats_mob")},
        {"Intent", {"Intent", "Controller"}, {0.88f, 0.88f, 0.92f, 1.0f}, "AgentIntent: what it wants this tick, and who writes it"},
        {"Team", {"Team", "SelfHit"}, {0.75f, 0.95f, 0.4f, 1.0f}, "Team: its side (and whether its own shots hit it)"},
        {"Inventory", {"Inventory"}, {0.85f, 0.6f, 0.4f, 1.0f}, "Inventory: its ammo and resources"},
        {"Respawn", {"Respawn", "AgentLife"}, {0.8f, 0.8f, 0.55f, 1.0f}, "The Respawn node: down, dead and back"},
        {"LootSpawner", {"LootDrop"}, {0.85f, 0.7f, 0.5f, 1.0f}, "The LootSpawner node: what it drops"},
    });
}

} // namespace squadfare
