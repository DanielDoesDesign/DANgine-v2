#include "systems.h"
#include <dangine/area_cull.h>
#include "weapons.h"


#include "hud.h"
#include "player.h"
#include "prefabs.h"
#include "progression.h"
#include "rigs.h"
#include "town.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <format>

using dangine::Entity;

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

glm::mat4 modelMatrix(const dangine::Transform& t) {
    glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), t.position), glm::radians(t.yawDeg), {0, 1, 0});
    if (t.pitchDeg != 0.0f) m = glm::rotate(m, glm::radians(t.pitchDeg), {1, 0, 0});
    if (t.rollDeg != 0.0f) m = glm::rotate(m, glm::radians(t.rollDeg), {0, 0, 1});
    return glm::scale(m, t.scale);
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
    reg.each<dangine::LightSource, dangine::Transform>([&](Entity, dangine::LightSource& l, dangine::Transform& t) {
        ctx.scene.world.lighting.lights.push_back({t.position + glm::vec3(0.0f, l.height, 0.0f), l.color, l.radius});
    });
    // Static sprites: one light sample each.
    reg.each<dangine::SpriteVisual, dangine::Transform>([&](Entity e, dangine::SpriteVisual& s, dangine::Transform& t) {
        if (reg.has<dangine::Body>(e)) return;
        const glm::vec3 light = s.fullbright ? glm::vec3(1.0f)
                                             : dangine::sampleGridLight(ctx.scene.world.map, ctx.scene.world.lighting,
                                                                        t.position + glm::vec3(0, 0.5f, 0));
        reg.add<dangine::LitTint>(e, {light});
    });
    // Static models: bake a lit copy per instance.
    reg.each<dangine::ModelVisual, dangine::Transform>([&](Entity e, dangine::ModelVisual& m, dangine::Transform& t) {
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

void playerSyncSystem(GameContext& ctx) {
    if (dangine::Transform* t = ctx.scene.registry.get<dangine::Transform>(ctx.scene.playerEntity)) {
        t->position = ctx.player->body().position;
        t->yawDeg = glm::degrees(ctx.player->camera().yaw);
    }
}

void pickupSystem(GameContext& ctx) {
    auto& reg = ctx.scene.registry;
    Inventory* inv = reg.get<Inventory>(ctx.scene.playerEntity);
    const dangine::Transform* pt = reg.get<dangine::Transform>(ctx.scene.playerEntity);
    if (!inv || !pt) return;
    int gemsLeft = 0;
    reg.each<Pickup>([&](Entity, Pickup& p) { gemsLeft += p.item == "gem" ? p.count : 0; });
    reg.each<Pickup, dangine::Transform>([&](Entity e, Pickup& p, dangine::Transform& t) {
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
        reg.each<Brain, dangine::Body>([](Entity, Brain& brain, dangine::Body& body) {
            brain.state = Brain::State::Wander;
            body.input = {};
        });
        return;
    }
    const dangine::Transform* target = reg.get<dangine::Transform>(ctx.scene.playerEntity);
    reg.each<Brain, dangine::Body, dangine::Transform>([&](Entity e, Brain& brain, dangine::Body& body, dangine::Transform& t) {
        if (reg.has<dangine::Asleep>(e)) return; // far away: it does not think (sleep.h)
        const glm::vec3 pos = body.controller.position;
        body.input = {};
        glm::vec3 goal = pos;
        bool moving = false;

        // Senses: can it see the player?
        const float dist = target ? horizontal(pos, target->position) : 1e9f;
        const bool leashed = horizontal(pos, brain.home) > brain.leash * 1.6f; // too far from home: go back
        const glm::vec3 eye = pos + glm::vec3(0, 0.4f, 0), seen = target ? target->position + glm::vec3(0, 1.0f, 0) : eye;
        const bool sees = target && !ctx.player->noclip() && !leashed && dist < brain.sightRange &&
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

void bodySystem(GameContext& ctx, float dt) {
    const dangine::Transform* player = ctx.scene.registry.get<dangine::Transform>(ctx.scene.playerEntity);
    ctx.scene.registry.each<dangine::Body, dangine::Transform>([&](Entity e, dangine::Body& body, dangine::Transform& t) {
        if (ctx.scene.registry.has<dangine::Asleep>(e)) return; // far away: it holds still (sleep.h)
        body.controller.update(ctx.scene.world.collision, body.input, dt, body.settings);
        // Bodies are not in the static world, so keep them out of the player's space by hand.
        if (player && !ctx.player->noclip()) {
            const glm::vec3 d = body.controller.position - player->position;
            const float dist = glm::length(glm::vec2(d.x, d.z));
            const float minDist = body.settings.halfWidth + ctx.player->settings().halfWidth + 0.15f;
            if (dist < minDist && std::abs(d.y) < 1.5f) {
                const glm::vec2 dir = dist > 1e-4f ? glm::vec2(d.x, d.z) / dist : glm::vec2(1.0f, 0.0f);
                const glm::vec3 push(dir.x * (minDist - dist), 0.0f, dir.y * (minDist - dist));
                body.controller.position += ctx.scene.world.collision.move(body.controller.bounds(body.settings), push).moved;
            }
        }
        t.position = body.controller.position;
        if (const Squash* sq = ctx.scene.registry.get<Squash>(e)) {
            const float stretch = std::clamp(1.0f + body.controller.velocity.y * sq->amount, 0.75f, 1.3f);
            t.scale = {1.0f / std::sqrt(stretch), stretch, 1.0f / std::sqrt(stretch)};
        }
    });
}

void combatSystem(GameContext& ctx, float dt) {
    auto& reg = ctx.scene.registry;
    Health* playerHp = reg.get<Health>(ctx.scene.playerEntity);
    const dangine::Transform* pt = reg.get<dangine::Transform>(ctx.scene.playerEntity);
    reg.each<Health>([&](Entity, Health& h) { h.hurtFlash = std::max(0.0f, h.hurtFlash - dt); });

    reg.each<Attacker, dangine::Transform>([&](Entity e, Attacker& a, dangine::Transform& t) {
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
    reg.each<Health, dangine::Transform>([&](Entity e, Health& h, dangine::Transform& t) {
        if (h.hp > 0.0f) return;
        if (e == ctx.scene.playerEntity) {
            ctx.hud->message("You collapse... and wake at the entrance.");
            ctx.player->spawn(ctx.scene.world.map, ctx.scene.world.collision);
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
            const Entity drop = spawnPrefab(ctx, prefab, at);
            if (drop != dangine::kNoEntity) {
                if (Pickup* p = reg.get<Pickup>(drop)) p->count = count;
                reg.add<dangine::LitTint>(drop, {dangine::sampleGridLight(ctx.scene.world.map, ctx.scene.world.lighting, at + glm::vec3(0, 0.5f, 0))});
            }
            return;
        }
        reg.destroy(e);
    });
}

void portalSystem(GameContext& ctx, float dt) {
    const dangine::Transform* pt = ctx.scene.registry.get<dangine::Transform>(ctx.scene.playerEntity);
    if (!pt || ctx.scene.travel || ctx.player->noclip()) return;
    const glm::vec3 feet = pt->position + glm::vec3(0.0f, 0.1f, 0.0f);
    ctx.scene.registry.each<Sealed>([&](Entity, Sealed& s) { s.cooldown = std::max(0.0f, s.cooldown - dt); });
    ctx.scene.registry.each<dangine::Portal>([&](Entity e, dangine::Portal& p) {
        if (ctx.scene.travel) return;
        const auto& b = p.trigger;
        if (feet.x > b.min.x && feet.x < b.max.x && feet.y > b.min.y && feet.y < b.max.y && feet.z > b.min.z &&
            feet.z < b.max.z) {
            if (Sealed* seal = ctx.scene.registry.get<Sealed>(e); seal && !ctx.scene.flags.contains(seal->flag)) {
                if (seal->cooldown <= 0.0f) ctx.hud->message(seal->message);
                seal->cooldown = 4.0f;
                return;
            }
            ctx.scene.travel = dangine::Travel{p.level, p.spawn, p.message};
        }
    });
}

glm::vec3 markTint(glm::vec3 c, bool selected, bool hovered, double time) {
    if (selected) c = glm::mix(c, glm::vec3(1.0f, 0.8f, 0.3f), 0.5f) * 1.8f;
    if (hovered) c = c * 1.6f + glm::vec3(0.12f + 0.06f * static_cast<float>(std::sin(time * 5.0)));
    return (selected || hovered) ? glm::min(c, glm::vec3(2.0f)) : c;
}

void renderSystem(GameContext& ctx, dangine::Renderer& r, double time, const dangine::AreaCull* cull) {
    { // The lights the haze glows around: the nearest few to the eye.
        const glm::vec3 eye = ctx.player->camera().position;
        std::vector<std::pair<float, dangine::ScatterLight>> near;
        ctx.scene.registry.each<dangine::LightSource, dangine::Transform>([&](dangine::Entity, dangine::LightSource& l, dangine::Transform& t) {
            const glm::vec3 p = t.position + glm::vec3(0.0f, l.height, 0.0f);
            const float d = glm::length(p - eye);
            if (d < 40.0f) near.push_back({d, {p, l.radius * 0.45f, l.color}});
        });
        std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<dangine::ScatterLight> lights;
        for (const auto& [d, l] : near) {
            if (static_cast<int>(lights.size()) == dangine::kMaxScatterLights) break;
            lights.push_back(l);
        }
        r.setScatterLights(lights);
    }
    auto& reg = ctx.scene.registry;
    const auto hurt = [&](Entity e, glm::vec3 c) {
        if (const dangine::Tint* tint = reg.get<dangine::Tint>(e)) c *= tint->color;
        const Health* h = reg.get<Health>(e);
        return (h && h->hurtFlash > 0.0f) ? glm::vec3(1.6f, 0.4f, 0.4f) : c;
    };
    const auto mark = [&](Entity e, glm::vec3 c) { return markTint(c, e == ctx.scene.selectedEntity, e == ctx.scene.highlight, time); };
    const auto culled = [&](Entity e) { // in an area the camera cannot see (area_cull.h)
        const dangine::InArea* in = cull ? reg.get<dangine::InArea>(e) : nullptr;
        return in && !cull->shows(in->area);
    };
    reg.each<dangine::SpriteVisual, dangine::Transform>([&](Entity e, dangine::SpriteVisual& s, dangine::Transform& t) {
        if (culled(e)) return;
        const dangine::LitTint* lit = reg.get<dangine::LitTint>(e);
        glm::vec3 light = lit ? lit->light : glm::vec3(1.0f);
        light = glm::max(light, glm::vec3(s.minLight));
        const double at = time + s.phase + static_cast<double>(e) * 0.37;
        const int frame = s.frames > 1 ? static_cast<int>(at * s.fps) % s.frames : 0;
        const float lift = s.lift + s.bob * static_cast<float>(std::sin(at * 3.0));
        r.drawSprite(s.texture, t.position + glm::vec3(0, lift, 0), s.size, dangine::spriteFrame(frame, s.frames),
                     glm::vec4(mark(e, hurt(e, light)), 1.0f));
    });
    reg.each<dangine::ModelVisual, dangine::Transform>([&](Entity e, dangine::ModelVisual& m, dangine::Transform& t) {
        if (!m.model || culled(e)) return;
        dangine::Transform shown = t;
        if (m.lift != 0.0f || m.bob != 0.0f || m.spin != 0.0f) {
            const double at = time + static_cast<double>(e) * 0.37;
            shown.position.y += m.lift + m.bob * static_cast<float>(std::sin(at * 3.0));
            shown.yawDeg += static_cast<float>(std::fmod(at * m.spin, 360.0));
        }
        const glm::mat4 mm = modelMatrix(shown);
        if (!m.baked.empty()) {
            const glm::vec4 tint(mark(e, m.tint), 1.0f);
            for (std::size_t i = 0; i < m.baked.size(); ++i) r.drawMesh(m.baked[i], m.model->textures[i], mm, tint);
            return;
        }
        // Moving model: light sampled where it stands now.
        const glm::vec3 light =
            dangine::sampleGridLight(ctx.scene.world.map, ctx.scene.world.lighting, t.position + glm::vec3(0, 0.5f, 0));
        const glm::vec4 tint(mark(e, hurt(e, light) * m.tint), 1.0f);
        for (std::size_t i = 0; i < m.model->meshes.size(); ++i) {
            r.drawMesh(m.model->meshes[i], m.model->textures[i], mm, tint);
        }
    });    // Rigs (rigs.h): posed by their Animator, lit like moving models.
    reg.each<dangine::RigVisual, dangine::Transform>([&](Entity e, dangine::RigVisual& v, dangine::Transform& t) {
        if (!v.rig || culled(e)) return;
        const glm::vec3 light = dangine::sampleGridLight(ctx.scene.world.map, ctx.scene.world.lighting, t.position + glm::vec3(0, 0.5f, 0));
        drawRig(r, *v.rig, reg.get<dangine::Animator>(e), modelMatrix(t), glm::vec4(mark(e, hurt(e, light) * v.tint), 1.0f));
    });
}
