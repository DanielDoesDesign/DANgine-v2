#include "dungeons.h"

#include <dangine/dungeon_gen.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

using dangine::EntityId;
using nlohmann::json;

namespace {

constexpr float kBossHp = 4.0f, kBossDamage = 1.4f, kBossSize = 1.6f;
constexpr int kBossBounty = 3;

struct Pick { // deterministic tile picker inside rooms (same seed, same furniture)
    std::uint32_t s;
    int below(int n) {
        s = s * 1664525u + 1013904223u;
        return static_cast<int>((s >> 8) % static_cast<std::uint32_t>(std::max(n, 1)));
    }
};

// A tile's centre as an entity "pos" (tiles exist only inside the generator; levels place by position).
json tilePos(glm::ivec2 t, float tileSize) { return json::array({(t.x + 0.5f) * tileSize, (t.y + 0.5f) * tileSize}); }

} // namespace

json buildGeneratedDungeon(const json& level) {
    json out = level;
    const json& g = level.at("generate");
    const float ts = level.value("tileSize", 2.0f);
    dangine::DungeonGenSettings s;
    s.seed = g.value("seed", 1u);
    s.width = g.value("width", 36);
    s.height = g.value("height", 28);
    s.rooms = g.value("rooms", 8);
    s.minRoom = g.value("minRoom", 3);
    s.maxRoom = g.value("maxRoom", 6);
    s.loops = g.value("loops", 2);
    const dangine::DungeonLayout d = dangine::generateDungeon(s);

    std::vector<std::string> rows = d.rows;
    const dangine::DungeonRoom& start = d.rooms[static_cast<std::size_t>(d.startRoom)];
    const dangine::DungeonRoom& end = d.rooms[static_cast<std::size_t>(d.endRoom)];
    out["grid"] = rows;

    const json& p = level.value("populate", json::object());
    json entities = json::array();
    Pick pick{s.seed * 31u + 7u};
    std::vector<glm::ivec2> used{start.centre(), end.centre()};
    const auto freeTile = [&](const dangine::DungeonRoom& r) {
        for (int tries = 0; tries < 30; ++tries) {
            const glm::ivec2 t = r.min + glm::ivec2(pick.below(r.size.x), pick.below(r.size.y));
            if (std::find(used.begin(), used.end(), t) == used.end()) {
                used.push_back(t);
                return t;
            }
        }
        return r.centre();
    };

    // The way out: a door set into the start room's wall, nearest the arrival: a recess carved out
    // of a wall tile whose back and sides stay solid, off the room's corners. Else stairs in a corner.
    const auto solid = [&](glm::ivec2 t) {
        return t.y >= 0 && t.y < static_cast<int>(rows.size()) && t.x >= 0 && t.x < static_cast<int>(rows[0].size()) &&
               rows[static_cast<std::size_t>(t.y)][static_cast<std::size_t>(t.x)] == '#';
    };
    struct Wall { glm::ivec2 out; float yaw; }; // outward from the room; the door's yaw (room toward +z at 0)
    constexpr Wall kWalls[] = {{{0, -1}, 0.0f}, {{0, 1}, 180.0f}, {{-1, 0}, 90.0f}, {{1, 0}, 270.0f}};
    struct Door { glm::ivec2 recess, front; float yaw; };
    std::optional<Door> door;
    int best = 1 << 30;
    const glm::ivec2 lo = start.min, hi = start.min + start.size - 1;
    for (const Wall& w : kWalls) {
        const glm::ivec2 side(w.out.y, w.out.x);
        for (int y = lo.y; y <= hi.y; ++y) {
            for (int x = lo.x; x <= hi.x; ++x) {
                const glm::ivec2 front(x, y), t = front + w.out, d = front - start.centre();
                if ((x == lo.x || x == hi.x) && (y == lo.y || y == hi.y)) continue; // a corner
                if (front == start.centre() || d.x * d.x + d.y * d.y >= best) continue;
                if (!solid(t) || !solid(t + w.out) || !solid(t + side) || !solid(t - side)) continue;
                best = d.x * d.x + d.y * d.y;
                door = Door{t, front, w.yaw};
            }
        }
    }
    if (door) {
        rows[static_cast<std::size_t>(door->recess.y)][static_cast<std::size_t>(door->recess.x)] = '.';
        out["grid"] = rows;
        used.push_back(door->front);
        entities.push_back({{"type", "exit_door"}, {"pos", tilePos(door->recess, ts)}, {"yaw", door->yaw}});
        const glm::vec2 away = glm::vec2(start.centre() - door->recess); // arrive facing away from the door
        entities.push_back({{"type", "player_start"}, {"pos", tilePos(start.centre(), ts)}, {"yaw", std::round(glm::degrees(std::atan2(away.x, away.y)))}});
    } else {
        used.push_back(start.min);
        entities.push_back({{"type", "exit"}, {"pos", tilePos(start.min, ts)}}); // stairs back up, beside the arrival
        entities.push_back({{"type", "player_start"}, {"pos", tilePos(start.centre(), ts)}, {"yaw", 0.0}});
    }
    for (const dangine::DungeonRoom& r : d.rooms) { // two torches per room, opposite corners
        for (glm::ivec2 t : {glm::ivec2(r.min.x + r.size.x - 1, r.min.y), glm::ivec2(r.min.x, r.min.y + r.size.y - 1)}) {
            if (std::find(used.begin(), used.end(), t) != used.end()) continue;
            used.push_back(t);
            entities.push_back({{"type", "torch"}, {"pos", tilePos(t, ts)}});
        }
    }
    // Monsters in every room but the first (and the boss's).
    std::vector<std::string> kinds = p.value("monsters", std::vector<std::string>{"slime"});
    const int monsters = p.value("count", 6);
    std::vector<int> rooms;
    for (int i = 0; i < static_cast<int>(d.rooms.size()); ++i) {
        if (i != d.startRoom && i != d.endRoom) rooms.push_back(i);
    }
    if (rooms.empty()) rooms.push_back(d.endRoom);
    for (int m = 0; m < monsters; ++m) {
        const dangine::DungeonRoom& r = d.rooms[static_cast<std::size_t>(rooms[static_cast<std::size_t>(m) % rooms.size()])];
        entities.push_back({{"type", kinds[static_cast<std::size_t>(m) % kinds.size()]}, {"pos", tilePos(freeTile(r), ts)}});
    }
    for (int i = 0; i < p.value("gems", 4); ++i) {
        entities.push_back({{"type", "gem"}, {"pos", tilePos(freeTile(d.rooms[static_cast<std::size_t>(pick.below(static_cast<int>(d.rooms.size())))]), ts)}});
    }
    if (p.value("potion", true)) {
        entities.push_back({{"type", "potion"}, {"pos", tilePos(freeTile(d.rooms[static_cast<std::size_t>(rooms[rooms.size() / 2])]), ts)}});
    }
    if (p.contains("boss")) {
        entities.push_back({{"type", p["boss"].value("type", "slime")}, {"pos", tilePos(end.centre(), ts)}, {"boss", {{"title", p["boss"].value("title", "The Master")}}}});
    }
    out["entities"] = entities;
    return out;
}

void makeBoss(GameContext& ctx, EntityId e, const std::string& flag, const std::string& title) {
    auto& reg = ctx.scene.registry;
    reg.add<Boss>(e, {flag, title});
    if (Health* h = reg.get<Health>(e)) h->max = h->hp = h->max * kBossHp;
    if (Attacker* a = reg.get<Attacker>(e)) {
        a->damage *= kBossDamage;
        a->range *= 1.3f;
    }
    if (dangine::Transform* t = reg.get<dangine::Transform>(e)) t->scale *= kBossSize;
    if (dangine::SpriteVisual* s = reg.get<dangine::SpriteVisual>(e)) s->size *= kBossSize;
    if (dangine::Body* b = reg.get<dangine::Body>(e)) {
        b->settings.halfWidth *= 1.4f;
        b->settings.height *= kBossSize;
    }
    if (Bounty* b = reg.get<Bounty>(e)) b->xp *= kBossBounty;
    if (Loot* l = reg.get<Loot>(e)) l->count += 5;
    if (dangine::Name* n = reg.get<dangine::Name>(e)) n->kind = title;
    const dangine::Tint* old = reg.get<dangine::Tint>(e);
    reg.add<dangine::Tint>(e, {(old ? old->color : glm::vec3(1.0f)) * glm::vec3(1.25f, 0.85f, 0.85f)}); // a sickly red cast
}

void finishDungeon(GameContext& ctx, const json& level) {
    if (const json& exit = level.value("exit", json()); exit.is_object()) {
        ctx.scene.registry.each<dangine::Portal>([&](EntityId, dangine::Portal& p) {
            p.level = exit.value("level", p.level);
            p.spawn = exit.value("spawn", p.spawn);
        });
    }
    if (level.value("door", json()) != json(true)) { // exit doors stand open unless the level asks for doors
        std::vector<EntityId> doors;
        ctx.scene.registry.each<DoorLeaf>([&](EntityId e, DoorLeaf&) { doors.push_back(e); });
        for (const EntityId e : doors) {
            const EntityId leaf = ctx.scene.registry.get<DoorLeaf>(e)->leaf;
            if (const dangine::ModelVisual* m = ctx.scene.registry.get<dangine::ModelVisual>(leaf)) {
                for (const dangine::MeshHandle h : m->baked) ctx.scene.renderer->destroyMesh(h);
            }
            ctx.scene.registry.destroy(leaf);
            ctx.scene.registry.remove<DoorLeaf>(e);
        }
    }
    // The boss: the entity whose entry carries "boss": {"title": ...}.
    const json& entries = level.value("entities", json::array());
    std::vector<std::pair<EntityId, std::string>> bosses;
    ctx.scene.registry.each<dangine::LevelRef>([&](EntityId e, dangine::LevelRef& ref) {
        if (ref.index < 0 || ref.index >= static_cast<int>(entries.size())) return;
        const json& b = entries[static_cast<std::size_t>(ref.index)].value("boss", json());
        if (b.is_object()) bosses.emplace_back(e, b.value("title", "The Master"));
    });
    for (const auto& [e, title] : bosses) {
        if (ctx.scene.flags.contains(level.value("clears", ""))) ctx.scene.registry.destroy(e); // already slain: the hall stands empty
        else makeBoss(ctx, e, level.value("clears", ""), title);
    }
}

void applyEntityParams(GameContext& ctx, EntityId e, const json& params) {
    if (dangine::Portal* p = ctx.scene.registry.get<dangine::Portal>(e)) {
        p->level = params.value("to", p->level);
        if (auto it = ctx.scene.world.spawns.find("_door"); it != ctx.scene.world.spawns.end()) { // the entrance's arrival point
            const json& name = params.value("door", json());
            ctx.scene.world.spawns[name.is_string() ? name.get<std::string>() : "crypt_door"] = it->second;
            ctx.scene.world.spawns.erase(it);
        }
        if (params.contains("requires")) {
            ctx.scene.registry.add<dangine::Sealed>(e, {params["requires"].get<std::string>(),
                                         params.value("sealed", std::string("The way is barred."))});
        }
    }
}
