#include "systems.h"
#include <dangine/area_cull.h>
#include <dangine/core_systems.h>
#include "weapons.h"


#include "hud.h"
#include <dangine/player.h>
#include "prefabs.h"
#include "progression.h"
#include "rigs.h"
#include "town.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <format>

using dangine::EntityId;

namespace {
constexpr float kHurtFlash = 0.25f;

float wrapRad(float a) {
    while (a > glm::pi<float>()) a -= glm::two_pi<float>();
    while (a < -glm::pi<float>()) a += glm::two_pi<float>();
    return a;
}

std::uint32_t nextRandom(std::uint32_t& s) { // xorshift32: deterministic per entity
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

float horizontal(const glm::vec3& a, const glm::vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }

// A solid (a box, a block or ramp, a hill) between the two points?
bool blocksSight(const dangine::CollisionWorld& world, const glm::vec3& from, const glm::vec3& to) {
    const float len = glm::length(to - from);
    dangine::RayHit hit;
    return len > 1e-4f && world.raycast(from, (to - from) / len, len, hit);
}
} // namespace

const char* brainStateName(Brain::State s) {
    switch (s) {
    case Brain::State::Wander: return "wander";
    case Brain::State::Chase: return "chase";
    case Brain::State::Attack: return "attack";
    }
    return "?";
}

void lightingSystem(GameContext& ctx) {
    auto& reg = ctx.scene.registry;
    const glm::vec3 sunDirection = ctx.scene.world.lighting.sunDirection, sunColor = ctx.scene.world.lighting.sunColor; // set by the level
    ctx.scene.world.lighting = {};
    ctx.scene.world.lighting.ambient = ctx.scene.world.map.ambient;
    ctx.scene.world.lighting.sunDirection = sunDirection;
    ctx.scene.world.lighting.sunColor = sunColor;
    reg.each<dangine::LightSource, dangine::Transform>([&](EntityId, dangine::LightSource& l, dangine::Transform& t) {
        ctx.scene.world.lighting.lights.push_back({t.position + glm::vec3(0.0f, l.height, 0.0f), l.color, l.radius});
    });
    // Static sprites: one light sample each.
    reg.each<dangine::SpriteVisual, dangine::Transform>([&](EntityId e, dangine::SpriteVisual& s, dangine::Transform& t) {
        if (reg.has<dangine::Body>(e)) return;
        const glm::vec3 light = s.fullbright ? glm::vec3(1.0f)
                                             : dangine::sampleGridLight(ctx.scene.world.map, ctx.scene.world.lighting,
                                                                        t.position + glm::vec3(0, 0.5f, 0));
        reg.add<dangine::LitTint>(e, {light});
    });
    // Static models: bake a lit copy per instance.
    reg.each<dangine::ModelVisual, dangine::Transform>([&](EntityId e, dangine::ModelVisual& m, dangine::Transform& t) {
        if (reg.has<dangine::Body>(e) || !m.model) return;
        for (dangine::MeshHandle h : m.baked) ctx.scene.renderer->destroyMesh(h);
        m.baked.clear();
        for (const dangine::ModelPart& part : m.model->obj.parts) {
            dangine::MeshData mesh = part.mesh;
            dangine::bakeGridLighting(mesh, ctx.scene.world.map, ctx.scene.world.lighting, modelMatrix(t));
            m.baked.push_back(ctx.scene.renderer->createMesh(mesh));
        }
    });
}

void pickupSystem(GameContext& ctx) {
    auto& reg = ctx.scene.registry;
    Inventory* inv = reg.get<Inventory>(ctx.scene.playerEntity);
    const dangine::Transform* pt = reg.get<dangine::Transform>(ctx.scene.playerEntity);
    if (!inv || !pt) return;
    int gemsLeft = 0;
    reg.each<Pickup>([&](EntityId, Pickup& p) { gemsLeft += p.item == "gem" ? p.count : 0; });
    reg.each<Pickup, dangine::Transform>([&](EntityId e, Pickup& p, dangine::Transform& t) {
        if (horizontal(pt->position, t.position) >= p.radius || std::abs(pt->position.y - t.position.y) > 1.2f) return;
        if (p.item.starts_with("weapon:") && armoryFull(ctx)) return; // hands full: E swaps (town.cpp "take")
        if (!giveItem(ctx, p.item, p.count)) return; // e.g. a weapon already carried: leave it lying
        if (p.item == "gem") {
            gemsLeft -= p.count;
            ctx.hud->message(std::format("You pick up {}. ({} gems{})", itemLabel(p.item, p.count), inv->gems,
                                         gemsLeft == 0 ? "; none left here" : ""));
        } else if (!p.item.starts_with("weapon:")) { // weapons announce themselves when readied
            ctx.hud->message(std::format("You pick up {}.", itemLabel(p.item, p.count)));
        }
        reg.destroy(e);
    });
}

void brainSystem(GameContext& ctx, float dt) {
    auto& reg = ctx.scene.registry;
    if (ctx.cheats.freezeAI()) { // frozen: stand still, never attack
        reg.each<Brain, dangine::Body>([](EntityId, Brain& brain, dangine::Body& body) {
            brain.state = Brain::State::Wander;
            body.input = {};
        });
        return;
    }
    const dangine::Transform* target = reg.get<dangine::Transform>(ctx.scene.playerEntity);
    reg.each<Brain, dangine::Body, dangine::Transform>([&](EntityId e, Brain& brain, dangine::Body& body, dangine::Transform& t) {
        if (reg.has<dangine::Asleep>(e)) return; // far away: it does not think (sleep.h)
        const glm::vec3 pos = body.controller.position;
        body.input = {};
        glm::vec3 goal = pos;
        bool moving = false;

        // Senses: can it see the player?
        const float dist = target ? horizontal(pos, target->position) : 1e9f;
        const bool leashed = horizontal(pos, brain.home) > brain.leash * 1.6f; // too far from home: go back
        const glm::vec3 eye = pos + glm::vec3(0, 0.4f, 0), seen = target ? target->position + glm::vec3(0, 1.0f, 0) : eye;
        const bool sees = target && !ctx.scene.player->noclip() && !leashed && dist < brain.sightRange &&
                          dangine::gridLineOfSight(ctx.scene.world.map, eye, seen) && !blocksSight(ctx.scene.world.collision, eye, seen);
        const Attacker* attacker = reg.get<Attacker>(e);
        const float reach = attacker ? attacker->range * 0.85f : brain.attackRange;

        if (sees && dist <= reach) {
            brain.state = Brain::State::Attack;
            goal = target->position;
        } else if (sees) {
            brain.state = Brain::State::Chase;
            goal = target->position;
            moving = true;
            brain.path.clear();
        } else {
            if (brain.state != Brain::State::Wander) brain.path.clear();
            brain.state = Brain::State::Wander;
            brain.thinkTimer -= dt;
            if (brain.path.empty() && brain.thinkTimer <= 0.0f) {
                // Pick a random open tile within 3 tiles (of home, once it has strayed) and walk there.
                const glm::ivec2 from = dangine::gridTileAt(ctx.scene.world.map, pos);
                const bool strayed = horizontal(pos, brain.home) > brain.leash * 0.5f;
                const glm::ivec2 to = (strayed ? dangine::gridTileAt(ctx.scene.world.map, brain.home) : from) + glm::ivec2(static_cast<int>(nextRandom(brain.rng) % 7) - 3,
                                                        static_cast<int>(nextRandom(brain.rng) % 7) - 3);
                for (glm::ivec2 tile : dangine::findGridPath(ctx.scene.world.map, from, to)) {
                    brain.path.push_back(dangine::gridTileCenter(ctx.scene.world.map, tile));
                }
                brain.waypoint = brain.path.size() > 1 ? 1 : 0;
                brain.thinkTimer = 1.5f + static_cast<float>(nextRandom(brain.rng) % 100) / 40.0f;
            }
            if (brain.waypoint < brain.path.size()) {
                goal = brain.path[brain.waypoint];
                moving = true;
                if (horizontal(pos, goal) < 0.4f && ++brain.waypoint >= brain.path.size()) {
                    brain.path.clear();
                    moving = false;
                }
            }
        }

        // Face the goal (smoothly) and hop toward it.
        const glm::vec3 d = goal - pos;
        if (glm::length(glm::vec2(d.x, d.z)) > 0.05f) {
            const float desired = std::atan2(-d.x, -d.z);
            const float current = glm::radians(t.yawDeg) - glm::pi<float>(); // model faces +Z: yaw 0 = camera -Z
            const float turned = current + std::clamp(wrapRad(desired - current), -6.0f * dt, 6.0f * dt);
            t.yawDeg = glm::degrees(turned + glm::pi<float>());
            if (moving) {
                body.input.yaw = desired;
                body.input.move.y = 1.0f;
                body.input.jump = true; // slimes travel by hopping
            }
        }
    });
}

void combatSystem(GameContext& ctx, float dt) {
    auto& reg = ctx.scene.registry;
    Health* playerHp = reg.get<Health>(ctx.scene.playerEntity);
    const dangine::Transform* pt = reg.get<dangine::Transform>(ctx.scene.playerEntity);
    reg.each<Health>([&](EntityId, Health& h) { h.hurtFlash = std::max(0.0f, h.hurtFlash - dt); });

    reg.each<Attacker, dangine::Transform>([&](EntityId e, Attacker& a, dangine::Transform& t) {
        if (reg.has<dangine::Asleep>(e)) return; // far away: cannot reach the player anyway (sleep.h)
        a.timer = std::max(0.0f, a.timer - dt);
        const Brain* brain = reg.get<Brain>(e);
        if (!playerHp || !pt || a.timer > 0.0f || (brain && brain->state != Brain::State::Attack)) return;
        if (horizontal(t.position, pt->position) > a.range) return;
        a.timer = a.cooldown;
        if (ctx.cheats.god()) return; // god mode: the blow lands on nothing
        playerHp->hp = std::max(0.0f, playerHp->hp - a.damage);
        playerHp->hurtFlash = kHurtFlash;
    });

    // Deaths: monsters drop loot and vanish; the player wakes at the entrance.
    reg.each<Health, dangine::Transform>([&](EntityId e, Health& h, dangine::Transform& t) {
        if (h.hp > 0.0f) return;
        if (e == ctx.scene.playerEntity) {
            ctx.hud->message("You collapse... and wake at the entrance.");
            ctx.scene.player->spawn(ctx.scene.world.map, ctx.scene.world.collision);
            h.hp = h.max;
            return;
        }
        if (const Bounty* b = reg.get<Bounty>(e)) giveXp(ctx, b->xp, reg.get<dangine::Name>(e)->kind);
        if (const Boss* boss = reg.get<Boss>(e)) {
            ctx.scene.flags.insert(boss->flag);
            ctx.hud->banner(boss->title, "Vanquished");
        }
        if (const Loot* loot = reg.get<Loot>(e)) {
            const std::string prefab = loot->prefab;
            const int count = loot->count;
            const glm::vec3 at = t.position;
            reg.destroy(e);
            const EntityId drop = spawnPrefab(ctx, prefab, at);
            if (drop != dangine::kNoEntity) {
                if (Pickup* p = reg.get<Pickup>(drop)) p->count = count;
                reg.add<dangine::LitTint>(drop, {dangine::sampleGridLight(ctx.scene.world.map, ctx.scene.world.lighting, at + glm::vec3(0, 0.5f, 0))});
            }
            return;
        }
        reg.destroy(e);
    });
}
