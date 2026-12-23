#include <dangine/dungeon_gen.h>

#include <algorithm>
#include <deque>

namespace dangine {

namespace {

// Small deterministic generator (std distributions differ between standard libraries).
struct Rng {
    std::uint32_t s;
    std::uint32_t next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    int range(int lo, int hi) { return lo + static_cast<int>(next() % static_cast<std::uint32_t>(hi - lo + 1)); }
};

void carve(std::vector<std::string>& rows, glm::ivec2 t) { rows[static_cast<std::size_t>(t.y)][static_cast<std::size_t>(t.x)] = '.'; }

void corridor(std::vector<std::string>& rows, glm::ivec2 a, glm::ivec2 b, bool horizontalFirst) {
    const glm::ivec2 corner = horizontalFirst ? glm::ivec2(b.x, a.y) : glm::ivec2(a.x, b.y);
    const auto leg = [&](glm::ivec2 p, glm::ivec2 to) { // straight line, axis-aligned
        const glm::ivec2 step(to.x > p.x ? 1 : to.x < p.x ? -1 : 0, to.y > p.y ? 1 : to.y < p.y ? -1 : 0);
        carve(rows, p);
        while (p != to) {
            p += step;
            carve(rows, p);
        }
    };
    leg(a, corner);
    leg(corner, b);
}

} // namespace

DungeonLayout generateDungeon(const DungeonGenSettings& s) {
    DungeonLayout out;
    const int w = std::max(s.width, 8), h = std::max(s.height, 8);
    out.rows.assign(static_cast<std::size_t>(h), std::string(static_cast<std::size_t>(w), '#'));
    Rng rng{s.seed * 2654435761u + 0x9E3779B9u};
    if (rng.s == 0) rng.s = 1;

    // Rooms: random placements, rejected if they touch another room (keep a wall between).
    for (int attempt = 0; attempt < s.rooms * 30 && static_cast<int>(out.rooms.size()) < s.rooms; ++attempt) {
        DungeonRoom r;
        r.size = {rng.range(s.minRoom, s.maxRoom), rng.range(s.minRoom, s.maxRoom)};
        if (r.size.x > w - 2 || r.size.y > h - 2) continue;
        r.min = {rng.range(1, w - 1 - r.size.x), rng.range(1, h - 1 - r.size.y)};
        const bool clear = std::none_of(out.rooms.begin(), out.rooms.end(), [&](const DungeonRoom& o) {
            return r.min.x - 1 < o.min.x + o.size.x && o.min.x - 1 < r.min.x + r.size.x &&
                   r.min.y - 1 < o.min.y + o.size.y && o.min.y - 1 < r.min.y + r.size.y;
        });
        if (clear) out.rooms.push_back(r);
    }
    if (out.rooms.empty()) { // degenerate settings: one room filling the map
        out.rooms.push_back({{1, 1}, {w - 2, h - 2}});
    }
    for (const DungeonRoom& r : out.rooms) {
        for (int y = 0; y < r.size.y; ++y) {
            for (int x = 0; x < r.size.x; ++x) carve(out.rows, r.min + glm::ivec2(x, y));
        }
    }

    // Corridors: chain the rooms in left-to-right order (a spanning path), then a few loops.
    std::vector<int> order(out.rooms.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
    std::sort(order.begin(), order.end(), [&](int a, int b) { return out.rooms[a].centre().x < out.rooms[b].centre().x; });
    for (std::size_t i = 0; i + 1 < order.size(); ++i) {
        corridor(out.rows, out.rooms[order[i]].centre(), out.rooms[order[i + 1]].centre(), (rng.next() & 1) != 0);
    }
    for (int l = 0; l < s.loops && out.rooms.size() > 2; ++l) {
        const int a = rng.range(0, static_cast<int>(out.rooms.size()) - 1);
        const int b = rng.range(0, static_cast<int>(out.rooms.size()) - 1);
        if (a != b) corridor(out.rows, out.rooms[a].centre(), out.rooms[b].centre(), (rng.next() & 1) != 0);
    }

    // Start: the leftmost room. End: the room whose centre is furthest from it by walking.
    out.startRoom = order.front();
    std::vector<int> dist(static_cast<std::size_t>(w * h), -1);
    std::deque<glm::ivec2> queue{out.rooms[out.startRoom].centre()};
    dist[static_cast<std::size_t>(queue.front().y * w + queue.front().x)] = 0;
    while (!queue.empty()) {
        const glm::ivec2 p = queue.front();
        queue.pop_front();
        for (glm::ivec2 d : {glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1)}) {
            const glm::ivec2 n = p + d;
            const std::size_t i = static_cast<std::size_t>(n.y * w + n.x);
            if (out.rows[static_cast<std::size_t>(n.y)][static_cast<std::size_t>(n.x)] != '.' || dist[i] >= 0) continue;
            dist[i] = dist[static_cast<std::size_t>(p.y * w + p.x)] + 1;
            queue.push_back(n);
        }
    }
    int best = -1;
    for (std::size_t i = 0; i < out.rooms.size(); ++i) {
        const glm::ivec2 c = out.rooms[i].centre();
        const int d = dist[static_cast<std::size_t>(c.y * w + c.x)];
        if (d > best) {
            best = d;
            out.endRoom = static_cast<int>(i);
        }
    }
    return out;
}

} // namespace dangine
