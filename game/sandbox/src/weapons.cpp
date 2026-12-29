#include "weapons.h"

#include "game_data.h"
#include "hud.h"
#include <dangine/player.h>
#include "prefabs.h"
#include "progression.h"
#include "rigs.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <glm/gtc/matrix_transform.hpp>

#include <numbers>

namespace {

using dangine::EntityId;

constexpr float kHurtFlash = 0.25f;
constexpr float kArrowHitRadius = 0.55f;

// Rows of assets/data/weapons.csv; rebuilt when the table changes (hot reload, editor).
const std::vector<WeaponDef>& weaponTable() {
    static std::vector<WeaponDef> defs;
    static std::uint64_t built = ~0ull;
    const dangine::DataTable* t = gameTable("weapons");
    if (built == t->version() && !defs.empty()) return defs;
    built = t->version();
    defs.clear();
    for (int r = 0; r < t->rowCount(); ++r) {
        const WeaponDef d;
        WeaponDef w{.id = t->id(r)};
        if (w.id.empty()) continue;
        w.name = t->getString(r, "name", w.id);
        w.model = t->getString(r, "model");
        w.damage = t->getFloat(r, "damage", d.damage);
        w.reach = t->getFloat(r, "reach", d.reach);
        w.arc = t->getFloat(r, "arc", d.arc);
        w.targets = t->getInt(r, "targets", d.targets);
        w.cooldown = t->getFloat(r, "cooldown", d.cooldown);
        w.knockback = t->getFloat(r, "knockback", d.knockback);
        w.arrowSpeed = t->getFloat(r, "arrow_speed", d.arrowSpeed);
        w.price = t->getInt(r, "price", d.price);
        w.attack = t->getString(r, "attack");
        w.attack2 = t->getString(r, "attack2");
        w.attack2Damage = t->getFloat(r, "attack2_damage", d.attack2Damage);
        w.attack2Cooldown = t->getFloat(r, "attack2_cooldown", d.attack2Cooldown);
        w.ammo = t->getString(r, "ammo");
        w.pellets = t->getInt(r, "pellets", d.pellets);
        w.spread = t->getFloat(r, "spread", d.spread);
        w.projectile = t->getString(r, "projectile", d.projectile);
        if (w.projectile.empty()) w.projectile = d.projectile;
        w.splash = t->getFloat(r, "splash", d.splash);
        w.charge = t->getFloat(r, "charge", d.charge);
        w.chargeDamage = t->getFloat(r, "charge_damage", d.chargeDamage);
        if (w.id == "fists") defs.insert(defs.begin(), std::move(w));
        else defs.push_back(std::move(w));
    }
    if (defs.empty() || defs.front().id != "fists") {
        dangine::log::warn("weapons: no 'fists' row in weapons.csv; using defaults");
        defs.insert(defs.begin(), WeaponDef{.id = "fists", .name = "Fists", .damage = 12.0f, .cooldown = 0.45f});
    }
    return defs;
}

Armory* armoryOf(GameContext& ctx) { return ctx.scene.registry.get<Armory>(ctx.scene.playerEntity); }

glm::vec3 bodyCentre(GameContext& ctx, EntityId e) {
    return ctx.scene.registry.get<dangine::Transform>(e)->position + glm::vec3(0.0f, 0.35f, 0.0f);
}

// A flash that only fades: an explosion's fireball (a flame sprite and a light) or a pellet's puff.
void spawnFlash(GameContext& ctx, const glm::vec3& at, float size, float life, bool light) {
    const EntityId e = ctx.scene.registry.create();
    ctx.scene.registry.add<dangine::Name>(e, {"flash"});
    ctx.scene.registry.add<dangine::Transform>(e, {at - glm::vec3(0.0f, size * 0.5f, 0.0f), 0.0f});
    ctx.scene.registry.add<dangine::SpriteVisual>(e, {.texture = ctx.assets.torch, .size = {size, size}, .frames = 4, .fps = 4.0f / life, .fullbright = true});
    if (light) ctx.scene.registry.add<dangine::LightSource>(e, {.color = {2.0f, 1.1f, 0.45f}, .radius = 9.0f, .height = size * 0.5f});
    ctx.scene.registry.add<Projectile>(e, {.life = life, .stuck = true, .flash = true});
}

// A burst: everything damageable within `radius` is hurt, less towards the edge (the player too,
// at half, unless god mode: stand clear of your own rockets).
void explode(GameContext& ctx, const glm::vec3& at, float radius, float damage, float knockback, EntityId owner) {
    spawnFlash(ctx, at, std::max(1.2f, radius * 0.8f), 0.35f, true);
    std::vector<std::pair<EntityId, float>> hurt;
    ctx.scene.registry.each<Health, dangine::Transform>([&](EntityId e, Health&, dangine::Transform&) {
        const float d = glm::length(bodyCentre(ctx, e) - at);
        if (d >= radius) return;
        float amount = damage * (1.0f - 0.7f * d / radius);
        if (e == ctx.scene.playerEntity) {
            if (ctx.cheats.god()) return;
            amount *= 0.5f;
        }
        hurt.emplace_back(e, amount);
    });
    for (const auto& [e, amount] : hurt) hurtEntity(ctx, e, amount, at, knockback); // (owner: no friendly-fire rules yet)
    (void)owner;
}

// A projectile from the eye along the view: arrows arc and stick, spikes fly straight and stick,
// grenades fall and bounce until their fuse burns down, rockets fly straight and burst on anything.
void fireProjectile(GameContext& ctx, const WeaponDef& w, float damage) {
    const dangine::Camera& cam = ctx.scene.player->camera();
    const glm::vec3 start = cam.position + cam.forward() * 0.4f - glm::vec3(0.0f, 0.15f, 0.0f);
    const std::string& kind = w.projectile;
    const EntityId e = ctx.scene.registry.create();
    ctx.scene.registry.add<dangine::Name>(e, {kind});
    ctx.scene.registry.add<dangine::Transform>(e, {start, glm::degrees(cam.yaw)}); // the model flies tip first along its -z
    ctx.scene.registry.add<dangine::ModelVisual>(e, {ctx.scene.assets.model(*ctx.scene.renderer, blockbenchModelPath(kind == "arrow" ? "arrow" : kind))});
    Projectile p{.velocity = cam.forward() * w.arrowSpeed, .damage = damage, .knockback = w.knockback, .owner = ctx.scene.playerEntity};
    p.splash = w.splash;
    if (kind == "spike" || kind == "rocket") p.gravity = 0.0f;
    if (kind == "grenade") p.gravity = 1.0f, p.bounce = true, p.life = 2.2f, p.velocity += glm::vec3(0.0f, 2.5f, 0.0f); // lobbed
    if (kind == "rocket") {
        p.life = 6.0f;
        ctx.scene.registry.add<dangine::LightSource>(e, {.color = {1.6f, 0.9f, 0.4f}, .radius = 4.0f, .height = 0.0f}); // its exhaust
    }
    ctx.scene.registry.add<Projectile>(e, p);
}

// A hitscan gun: `pellets` rays in a cone of `spread` degrees, each stopping at the first body or
// wall; a body takes `damage` per pellet. A puff where each pellet hits. Returns the body hit hardest.
EntityId firePellets(GameContext& ctx, const WeaponDef& w, float damage) {
    static std::uint32_t seed = 0x9e3779b9u;
    const auto rnd = [] { seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5; return static_cast<float>(seed & 0xffffff) / 16777215.0f; };
    const dangine::Camera& cam = ctx.scene.player->camera();
    const glm::vec3 eye = cam.position, fwd = cam.forward(), right = cam.right(), up = cam.up();
    const float cone = std::tan(glm::radians(w.spread * 0.5f));
    std::vector<std::pair<EntityId, int>> hits;
    for (int i = 0; i < std::max(1, w.pellets); ++i) {
        const float a = rnd() * glm::two_pi<float>(), r = std::sqrt(rnd()) * cone;
        const glm::vec3 dir = glm::normalize(fwd + right * (std::cos(a) * r) + up * (std::sin(a) * r));
        float reach = 60.0f;
        dangine::RayHit wall;
        if (ctx.scene.world.collision.raycast(eye, dir, reach, wall)) reach = wall.distance;
        EntityId victim = dangine::kNoEntity;
        ctx.scene.registry.each<Health, dangine::Transform>([&](EntityId e, Health&, dangine::Transform&) {
            if (e == ctx.scene.playerEntity) return;
            const glm::vec3 c = bodyCentre(ctx, e);
            const float t = glm::dot(c - eye, dir);
            if (t <= 0.0f || t >= reach || glm::length(eye + dir * t - c) > 0.5f) return;
            reach = t, victim = e;
        });
        if (victim != dangine::kNoEntity) {
            auto it = std::find_if(hits.begin(), hits.end(), [&](const auto& h) { return h.first == victim; });
            if (it == hits.end()) hits.emplace_back(victim, 1);
            else ++it->second;
        }
        if (reach < 60.0f) spawnFlash(ctx, eye + dir * (reach - 0.05f), 0.25f, 0.15f, false);
    }
    EntityId hardest = dangine::kNoEntity;
    int most = 0;
    for (const auto& [e, n] : hits) {
        hurtEntity(ctx, e, damage * static_cast<float>(n), eye, w.knockback * std::min(1.0f, static_cast<float>(n) / 3.0f));
        if (n > most) most = n, hardest = e;
    }
    return hardest;
}

} // namespace

std::span<const WeaponDef> weaponDefs() { return weaponTable(); }

const WeaponDef* findWeapon(std::string_view id) {
    for (const WeaponDef& w : weaponTable()) {
        if (w.id == id) return &w;
    }
    return nullptr;
}

const WeaponDef& equippedWeapon(const GameContext& ctx) {
    const Armory* a = ctx.scene.registry.get<Armory>(ctx.scene.playerEntity);
    if (!a || a->owned.empty()) return weaponTable()[0];
    const WeaponDef* w = findWeapon(a->owned[static_cast<std::size_t>(a->equipped) % a->owned.size()]);
    return w ? *w : weaponTable()[0];
}

void hurtEntity(GameContext& ctx, EntityId target, float damage, const glm::vec3& from, float knockback) {
    Health* h = ctx.scene.registry.get<Health>(target);
    if (!h) return;
    h->hp -= damage;
    h->hurtFlash = kHurtFlash;
    if (dangine::Body* body = ctx.scene.registry.get<dangine::Body>(target)) {
        glm::vec3 away(body->controller.position.x - from.x, 0.0f, body->controller.position.z - from.z);
        away = glm::length(away) > 1e-4f ? glm::normalize(away) : glm::vec3(0.0f);
        body->controller.velocity += away * knockback + glm::vec3(0.0f, 1.5f + knockback * 0.2f, 0.0f);
        body->controller.onGround = false;
    }
}

const dangine::Clip* weaponAttackClip(GameContext& ctx, const WeaponDef& w, int which) {
    const std::string& name = which == 1 && !w.attack2.empty() ? w.attack2 : w.attack;
    if (name.empty()) return nullptr;
    const dangine::ClipLibrary* lib = loadAnimLibrary(ctx.scene, kWeaponAttackLibrary);
    return lib ? lib->find(name) : nullptr;
}

float weaponClipSpeed(const dangine::Clip& clip, float cooldown) {
    return std::max(1.0f, clip.duration / std::max(0.05f, cooldown));
}

bool armoryFull(GameContext& ctx) {
    const Armory* a = armoryOf(ctx);
    return a && static_cast<int>(a->owned.size()) > Armory::kSlots;
}

namespace {

// The blow itself: pellets, a projectile, or every damageable thing in the cone. `power`: the
// blow's charge (0..1), up to chargeDamage times the damage.
EntityId resolveAttack(GameContext& ctx, const WeaponDef& w, int which, float power = 0.0f) {
    const float damageScale = (which == 1 ? w.attack2Damage : 1.0f) * (1.0f + std::clamp(power, 0.0f, 1.0f) * (w.chargeDamage - 1.0f));
    if (w.pellets > 0) return firePellets(ctx, w, w.damage * damageScale * playerDamageScale(ctx));
    if (w.arrowSpeed > 0.0f) {
        fireProjectile(ctx, w, w.damage * damageScale * playerDamageScale(ctx));
        return dangine::kNoEntity; // it hits (or not) later
    }
    // Melee: everything damageable inside the cone, nearest first, up to the weapon's cleave.
    const glm::vec3 eye = ctx.scene.player->camera().position;
    const glm::vec3 fwd = ctx.scene.player->camera().forward();
    const glm::vec2 fwd2 = glm::normalize(glm::vec2(fwd.x, fwd.z));
    std::vector<std::pair<float, EntityId>> inReach;
    ctx.scene.registry.each<Health, dangine::Transform>([&](EntityId e, Health&, dangine::Transform& t) {
        if (e == ctx.scene.playerEntity) return;
        const glm::vec3 to = t.position + glm::vec3(0, 0.3f, 0) - eye;
        const float d = glm::length(glm::vec2(to.x, to.z));
        if (d >= w.reach || std::abs(to.y) > 2.0f) return;
        if (d > 0.3f && glm::dot(glm::vec2(to.x, to.z) / d, fwd2) < w.arc) return;
        inReach.emplace_back(d, e);
    });
    if (inReach.empty()) {
        return dangine::kNoEntity;
    }
    std::sort(inReach.begin(), inReach.end());
    if (inReach.size() > static_cast<std::size_t>(w.targets)) inReach.resize(static_cast<std::size_t>(w.targets));
    for (const auto& [d, e] : inReach) hurtEntity(ctx, e, w.damage * damageScale * playerDamageScale(ctx), eye, w.knockback);
    return inReach.front().second;
}

} // namespace

EntityId playerAttack(GameContext& ctx, int which, bool immediate) {
    Armory* armory = armoryOf(ctx);
    if (armory && (armory->cooldown > 0.0f || armory->hitAt >= 0.0f)) return dangine::kNoEntity;
    const WeaponDef& w = equippedWeapon(ctx);
    if (w.ranged()) { // the shot costs its ammo up front
        const std::string ammo = w.ammoName();
        int* count = ammoCount(ctx, ammo);
        if (!count || *count <= 0) {
            if (armory) armory->cooldown = 0.4f; // one click, not a message every frame
            ctx.hud->message(ammo == "arrows" ? "Your quiver is empty." : std::format("Out of {}.", ammo));
            return dangine::kNoEntity;
        }
        if (!ctx.cheats.infiniteAmmo()) --*count;
    }
    const float cooldown = w.cooldown * (which == 1 ? w.attack2Cooldown : 1.0f);
    float hitAt = -1.0f;
    if (const dangine::Clip* clip = immediate ? nullptr : weaponAttackClip(ctx, w, which)) {
        for (const dangine::ClipEvent& ev : clip->events) {
            if (ev.name == "hit" || ev.name == "release") {
                hitAt = ev.time / weaponClipSpeed(*clip, cooldown);
                break;
            }
        }
    }
    if (armory) {
        armory->cooldown = cooldown;
        armory->swing = 0.0f;
        armory->attack = which;
        armory->hitAt = hitAt;
        armory->blowPower = armory->power;
    }
    return hitAt >= 0.0f ? dangine::kNoEntity : resolveAttack(ctx, w, which, armory ? armory->power : 0.0f);
}

int* ammoCount(GameContext& ctx, std::string_view ammo) {
    Inventory* inv = ctx.scene.registry.get<Inventory>(ctx.scene.playerEntity);
    if (!inv) return nullptr;
    if (ammo == "arrows") return &inv->arrows;
    if (ammo == "shells") return &inv->shells;
    if (ammo == "spikes") return &inv->spikes;
    if (ammo == "rockets") return &inv->rockets;
    return nullptr;
}

void playerAttackInput(GameContext& ctx, bool primary, bool secondary) {
    Armory* a = armoryOf(ctx);
    const WeaponDef& w = equippedWeapon(ctx);
    static const dangine::CVar* chargeOn = dangine::cvars().find("sb_charge");
    const bool charges = w.charge > 0.0f && !w.ranged() && (!chargeOn || chargeOn->asBool());
    if (!a || !charges) { // guns and plain swings: attack while held, at the weapon's rhythm
        if (a) a->charging = false, a->power = 0.0f;
        if (primary) playerAttack(ctx, 0);
        else if (secondary) playerAttack(ctx, 1);
        return;
    }
    if (a->charging) { // winding up: let go and it strikes with what was built
        if (a->chargeWhich == 0 ? primary : secondary) return;
        a->charging = false;
        a->power = std::clamp(a->charge / w.charge, 0.0f, 1.0f);
        playerAttack(ctx, a->chargeWhich);
        a->power = 0.0f;
        return;
    }
    if ((primary || secondary) && a->cooldown <= 0.0f && a->hitAt < 0.0f) { // ready: start winding up
        a->charging = true;
        a->chargeWhich = primary ? 0 : 1;
        a->charge = 0.0f;
        a->swing = 1e9f; // no swing in progress
    }
}

float playerCharge(const GameContext& ctx) {
    const Armory* a = ctx.scene.registry.get<Armory>(ctx.scene.playerEntity);
    if (!a || !a->charging) return -1.0f;
    const float full = equippedWeapon(ctx).charge;
    return full > 0.0f ? std::clamp(a->charge / full, 0.0f, 1.0f) : -1.0f;
}

bool selectWeapon(GameContext& ctx, int slot) {
    Armory* a = armoryOf(ctx);
    if (!a || slot < 0 || slot >= static_cast<int>(a->owned.size())) return false;
    if (a->equipped != slot) {
        a->equipped = slot;
        a->swing = 1e9f;
        a->hitAt = -1.0f; // a blow still in the air is lost
        ctx.hud->message(std::format("You ready the {}.", equippedWeapon(ctx).name));
    }
    return true;
}

void cycleWeapon(GameContext& ctx, int step) {
    const Armory* a = armoryOf(ctx);
    if (!a || a->owned.size() < 2) return;
    const int n = static_cast<int>(a->owned.size());
    selectWeapon(ctx, ((a->equipped + step) % n + n) % n);
}

bool giveWeapon(GameContext& ctx, std::string_view id, bool ignoreSlots) {
    Armory* a = armoryOf(ctx);
    if (!a || !findWeapon(id) || std::find(a->owned.begin(), a->owned.end(), id) != a->owned.end()) return false;
    if (ignoreSlots || static_cast<int>(a->owned.size()) <= Armory::kSlots) {
        a->owned.emplace_back(id);
        selectWeapon(ctx, static_cast<int>(a->owned.size()) - 1);
        return true;
    }
    // Full: swap out the weapon in hand (slot 1 if bare-handed); it drops in front of the player.
    const int slot = a->equipped > 0 ? a->equipped : 1;
    const std::string old = a->owned[static_cast<std::size_t>(slot)];
    a->owned[static_cast<std::size_t>(slot)] = std::string(id);
    const dangine::Camera& cam = ctx.scene.player->camera();
    const glm::vec3 ahead = glm::normalize(glm::vec3(cam.forward().x, 0.0f, cam.forward().z) + glm::vec3(1e-4f));
    spawnPrefab(ctx, old, ctx.scene.player->body().position + ahead * 0.9f);
    a->equipped = -1; // force the "ready" message
    selectWeapon(ctx, slot);
    ctx.hud->message(std::format("You drop the {}.", findWeapon(old) ? findWeapon(old)->name : old));
    return true;
}

void armorySystem(GameContext& ctx, float dt) {
    if (Armory* a = armoryOf(ctx)) {
        a->cooldown = std::max(0.0f, a->cooldown - dt);
        if (a->charging) a->charge += dt;
        else a->swing += dt;
        if (a->hitAt >= 0.0f && a->swing >= a->hitAt) { // the clip's "hit" / "release" moment
            a->hitAt = -1.0f;
            resolveAttack(ctx, equippedWeapon(ctx), a->attack, a->blowPower);
        }
    }
}

void projectileSystem(GameContext& ctx, float dt) {
    auto& reg = ctx.scene.registry;
    std::vector<std::pair<EntityId, glm::vec3>> bursts; // (explode after the loop: it adds entities)
    reg.each<Projectile, dangine::Transform>([&](EntityId e, Projectile& p, dangine::Transform& t) {
        p.life -= dt;
        if (p.life <= 0.0f) {
            if (p.bounce && !p.flash) bursts.emplace_back(e, t.position); // a grenade's fuse
            else reg.destroy(e);
            return;
        }
        if (p.stuck) return;
        p.velocity.y -= 9.81f * p.gravity * dt;
        const glm::vec3 delta = p.velocity * dt;

        // Anything damageable near the segment travelled this step? (closest point on segment)
        EntityId victim = dangine::kNoEntity;
        float best = kArrowHitRadius;
        reg.each<Health, dangine::Transform>([&](EntityId other, Health&, dangine::Transform&) {
            if (other == p.owner) return;
            const glm::vec3 c = bodyCentre(ctx, other);
            const float len2 = glm::dot(delta, delta);
            const float s = len2 > 0.0f ? std::clamp(glm::dot(c - t.position, delta) / len2, 0.0f, 1.0f) : 0.0f;
            const float d = glm::length(t.position + delta * s - c);
            if (d < best) {
                best = d;
                victim = other;
            }
        });
        if (victim != dangine::kNoEntity) {
            if (p.splash > 0.0f) {
                bursts.emplace_back(e, t.position);
                p.life = 0.0f, p.stuck = true;
                return;
            }
            hurtEntity(ctx, victim, p.damage, t.position, p.knockback);
            reg.destroy(e);
            return;
        }

        // Ray along this step's travel: the tip stops where it meets a wall, a block (a ramp's
        // slope too) or the turf.
        const float len = glm::length(delta);
        dangine::RayHit hit;
        if (len > 0.0f && ctx.scene.world.collision.raycast(t.position, delta / len, len, hit)) {
            t.position = hit.point - delta / len * 0.02f;
            if (p.bounce) { // off the wall or floor, losing most of its speed
                p.velocity = glm::reflect(p.velocity, hit.normal) * 0.45f;
                t.position = hit.point + hit.normal * 0.05f;
                return;
            }
            if (p.splash > 0.0f) { // a rocket bursts on the wall
                bursts.emplace_back(e, hit.point + hit.normal * 0.1f);
                p.life = 0.0f, p.stuck = true;
                return;
            }
            p.stuck = true; // quivering in a wall or the turf for a while
            p.life = 6.0f;
        } else {
            t.position += delta;
        }
        if (glm::length(p.velocity) > 0.1f && !p.bounce) t.yawDeg = glm::degrees(std::atan2(-p.velocity.x, -p.velocity.z)); // tip first
    });
    for (const auto& [e, at] : bursts) {
        const Projectile* p = reg.get<Projectile>(e);
        if (p) explode(ctx, at, p->splash > 0.0f ? p->splash : 2.5f, p->damage, p->knockback * 2.0f, p->owner);
        reg.destroy(e);
    }
}

void drawViewModel(GameContext& ctx, dangine::Renderer& r, double time) {
    const WeaponDef& w = equippedWeapon(ctx);
    const Armory* a = ctx.scene.registry.get<Armory>(ctx.scene.playerEntity);
    if (w.model.empty() || !a || ctx.scene.player->noclip()) return;
    const dangine::ModelAsset* model = ctx.scene.assets.model(r, blockbenchModelPath(w.model));
    if (!model) return;
    const bool gun = w.gun();
    const bool bow = w.arrowSpeed > 0.0f && !gun;

    // Held in camera space (x right, y up, -z ahead), small and close: the same picture as a
    // full-size weapon at arm's length, but it never pokes through a wall you stand against.
    // Guns point ahead (their models along -z), low and to the right.
    const float shrink = gun ? 0.11f : bow ? 0.2f : 0.28f;
    glm::vec3 grip = gun ? glm::vec3(0.07f, -0.095f, -0.2f) : bow ? glm::vec3(0.07f, -0.07f, -0.2f) : glm::vec3(0.105f, -0.1f, -0.2f);
    float lean = gun ? 0.0f : bow ? -5.0f : -28.0f, tilt = gun ? 0.0f : 18.0f, turn = gun ? -3.0f : bow ? -70.0f : -25.0f; // bow: its curve shows

    // Walk bob: a figure-of-eight scaled by ground speed.
    const auto& body = ctx.scene.player->body();
    const float speed = body.onGround ? std::min(1.0f, std::hypot(body.velocity.x, body.velocity.z) / 6.0f) : 0.0f;
    const float phase = static_cast<float>(time) * 9.0f;
    grip.x += std::sin(phase * 0.5f) * 0.006f * speed;
    grip.y -= std::abs(std::cos(phase * 0.5f)) * 0.005f * speed;

    // Attack: melee chops forward and across; the bow kicks back toward the player.
    // An attack clip from the library (weapons.csv "attack"): it moves the bone "grip" in the
    // view-model frame (x right, y up, -z away); played fast enough to end before the next attack.
    glm::mat4 clipPose(1.0f);
    const dangine::Clip* clip = nullptr;
    if (!w.attack.empty()) {
        clip = weaponAttackClip(ctx, w, a->attack);
    }
    // Winding up a charge: the attack clip run backwards past its start (a reflection of its first
    // part about the start pose), further the longer it is held, trembling a little when full.
    if (a->charging) {
        const float c = playerCharge(ctx);
        const dangine::Clip* wind = weaponAttackClip(ctx, w, a->chargeWhich);
        float hit = 0.0f;
        if (wind) {
            for (const dangine::ClipEvent& ev : wind->events)
                if (ev.name == "hit" || ev.name == "release") hit = ev.time;
        }
        if (wind && hit > 0.0f) {
            const float back = std::min(hit * 0.7f, wind->duration) * (1.0f - (1.0f - c) * (1.0f - c)); // eases out
            const dangine::BoneTRS start = wind->sample("grip", 0.0f), ahead = wind->sample("grip", back);
            const glm::vec3 pos = start.position * 2.0f - ahead.position, rot = start.rotation * 2.0f - ahead.rotation;
            const float shake = c >= 1.0f ? std::sin(static_cast<float>(time) * 60.0f) * 0.6f : 0.0f;
            clipPose = glm::translate(glm::mat4(1.0f), pos * shrink) * glm::mat4_cast(dangine::eulerRotation(rot + glm::vec3(shake, 0.0f, shake)));
        } else { // no clip: drawn back and raised
            lean += c * 35.0f;
            grip += glm::vec3(0.02f, 0.015f, 0.04f) * c;
        }
        clip = nullptr; // the swing is not playing
    }
    if (clip && clip->duration > 0.0f) {
        const float speed = weaponClipSpeed(*clip, w.cooldown * (a->attack == 1 ? w.attack2Cooldown : 1.0f));
        const float t = a->swing * speed;
        if (t < clip->duration) {
            const dangine::BoneTRS trs = clip->sample("grip", t);
            clipPose = glm::translate(glm::mat4(1.0f), trs.position * shrink) * glm::mat4_cast(dangine::eulerRotation(trs.rotation)) *
                       glm::scale(glm::mat4(1.0f), trs.scale);
        }
    }
    const float swingTime = std::min(0.3f, w.cooldown * 0.8f);
    if (!clip && !a->charging && a->swing < swingTime) {
        const float k = std::sin(a->swing / swingTime * std::numbers::pi_v<float>);
        if (gun) { // recoil: kicks back and up, harder for the heavy ones
            const float kick = std::clamp(w.damage * std::max(1, w.pellets) / 60.0f, 0.4f, 1.6f);
            grip.z += k * 0.035f * kick;
            lean += k * 14.0f * kick;
        } else if (bow) {
            grip.z += k * 0.03f;
        } else {
            lean -= k * 75.0f;
            tilt += k * 30.0f;
            grip += glm::vec3(-0.06f, 0.02f, -0.02f) * k;
        }
    }
    const glm::mat4 held = glm::scale(
        glm::rotate(glm::rotate(glm::rotate(glm::translate(glm::mat4(1.0f), grip) * clipPose, glm::radians(tilt), {0, 0, 1}),
                                glm::radians(lean), {1, 0, 0}),
                    glm::radians(turn), {0, 1, 0}),
        glm::vec3(shrink));
    const glm::mat4 world = glm::inverse(ctx.scene.player->camera().view()) * held;
    // Lit like the world where the player stands, never pitch black.
    const glm::vec3 light = glm::clamp(
        dangine::sampleGridLight(ctx.scene.world.map, ctx.scene.world.lighting, ctx.scene.player->camera().position), glm::vec3(0.35f), glm::vec3(1.0f));
    for (std::size_t i = 0; i < model->meshes.size(); ++i) r.world().drawMesh(model->meshes[i], model->textures[i], world, glm::vec4(light, 1.0f));
}
