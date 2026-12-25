// Bridges and wall exits (docs/design/STREAMING.md stage 4): walkable passages between the overworld
// and a dungeon, and the opening a dungeon wall shows where its exit is. Same style as assets.js.
// Run (hidden Blockbench): node tools/blockbench/bb.mjs -f tools/blockbench/scripts/bridges.js
// Output: game/sandbox/assets/models/bb/<name>.obj/.mtl/.png and tools/blockbench/models/<name>.bbmodel.
//
// bridge_cave, bridge_stairs: a passage 2 m wide and 3 m tall (one dungeon tile) that drops 3 m
// through two bends, built on a plan of 2 m cells centred on the origin. The lowest floor (the
// dungeon end) is at y = 0, so the piece stands on a level floor; the outer end is 3 m up. Every
// rise is 3 units (0.19 m, under the player's 0.25 m step) per 8 units of tread, and every floor
// cube reaches down to y = -4, so each one is a collider (cubes under 4 units are not).
// Anchors, local metres (the game's copy: game/sandbox/src/bridges.cpp):
//   bridge_cave    outer (-4, 3, 5)      swap (-1.25, 2.25, 2)   inner (2, 0, -5)
//   bridge_stairs  outer (2, 3, 5)       swap (-0.75, 2.25, 2)   inner (-4, 0, -5)
// outer opens toward +z, inner toward -z; from swap (between the two bends) neither end is in sight.
//
// exit_door: a recess one tile wide (2 m) and 3 m tall set into a dungeon wall. The model is
// centred on the recess tile (carved out of the wall) with the room toward +z: a stone frame
// round the mouth, a dark arch at the back. exit_door_leaf is the shut door in that arch, in the
// same frame, so a level can show it or not.
// @include lib.js

// ---- passages ------------------------------------------------------------------------------
const CELL = 32, COL = 8, BASE = -4, RISE = 3;
const DIRS = { n: [0, -1], s: [0, 1], e: [1, 0], w: [-1, 0] };

// cells: [cx, cz, floor at entry (units), drop over the cell (0 or 12)], in walking order from the
// outer opening (on the +z side of the first cell) to the inner one (-z side of the last).
// look: headroom and lid (roof thickness) in units, wall thickness in columns, materials, roughness.
function passage(name, cells, look) {
    const rnd = rng(hashStr(name));
    const path = new Map(); // "gx,gz" -> { floor, ceil }
    const key = (x, z) => `${x},${z}`;
    cells.forEach(([cx, cz, h, drop], k) => {
        const prev = k > 0 ? cells[k - 1] : [cx, cz + 1];
        const d = [cx - prev[0], cz - prev[1]]; // the way we walk through it
        const jitter = look.rough ? [0, 1, 2, 3].map(() => 4 * Math.floor(rnd() * 3)) : [0, 0, 0, 0]; // per 1 m patch
        for (let i = 0; i < 4; i++) for (let j = 0; j < 4; j++) {
            const t = d[0] > 0 ? i : d[0] < 0 ? 3 - i : d[1] > 0 ? j : 3 - j; // tread order along d
            const floor = drop ? h - RISE * (t + 1) : h;
            const ceil = floor + look.headroom + jitter[(i >> 1) * 2 + (j >> 1)];
            path.set(key(4 * cx - 2 + i, 4 * cz - 2 + j), { floor, ceil });
        }
    });
    // Rough walls: a few columns along the sides of the middle cells stand into the passage
    // (it stays at least 1.5 m wide).
    if (look.rough) {
        cells.slice(2, -2).forEach(([cx, cz]) => {
            const side = Math.floor(rnd() * 4), along = 1 + Math.floor(rnd() * 2);
            const [i, j] = [[along, 0], [3, along], [along, 3], [0, along]][side];
            const gx = 4 * cx - 2 + i, gz = 4 * cz - 2 + j;
            const [ox, oz] = [[0, -1], [1, 0], [0, 1], [-1, 0]][side];
            if (!path.has(key(gx + ox, gz + oz))) path.delete(key(gx, gz)); // only against the outside
        });
    }
    // The walls: every column within `thick` of the passage, up to the highest roof it touches;
    // never past the planes of the two openings (the ends stay flush).
    let minZ = Infinity, maxZ = -Infinity;
    for (const k of path.keys()) { const z = +k.split(',')[1]; minZ = Math.min(minZ, z); maxZ = Math.max(maxZ, z); }
    const wall = new Map();
    for (const [k, p] of path) {
        const [x, z] = k.split(',').map(Number);
        for (let dx = -look.thick; dx <= look.thick; dx++) for (let dz = -look.thick; dz <= look.thick; dz++) {
            const w = key(x + dx, z + dz);
            if (path.has(w) || z + dz < minZ || z + dz > maxZ) continue;
            wall.set(w, Math.max(wall.get(w) || 0, p.ceil + look.lid));
        }
    }
    // Columns -> spans -> boxes: equal spans merge into rectangles.
    const spans = new Map(); // "y0,y1,kind" -> Set of "gx,gz"
    const add = (y0, y1, kind, k) => { const s = `${y0},${y1},${kind}`; if (!spans.has(s)) spans.set(s, new Set()); spans.get(s).add(k); };
    for (const [k, p] of path) { add(BASE, p.floor, 'floor', k); add(p.ceil, p.ceil + look.lid, 'roof', k); }
    const lump = (k) => { const [x, z] = k.split(',').map(Number); return look.rough ? 4 * (hashStr(`${name}/${x >> 1},${z >> 1}`) % 3) : 0; };
    for (const [k, top] of wall) add(BASE, top + lump(k), 'wall', k); // rough tops in 1 m patches
    const parts = [];
    for (const [s, set] of spans) {
        const [y0, y1, kind] = s.split(',');
        const cols = [...set].map((k) => k.split(',').map(Number)).sort((a, z) => a[1] - z[1] || a[0] - z[0]);
        const has = (x, z) => set.has(key(x, z));
        for (const [x0, z0] of cols) {
            if (!has(x0, z0)) continue;
            let x1 = x0; while (has(x1 + 1, z0)) x1++;
            let z1 = z0;
            for (;;) { let ok = true; for (let x = x0; x <= x1; x++) if (!has(x, z1 + 1)) ok = false; if (!ok) break; z1++; }
            for (let z = z0; z <= z1; z++) for (let x = x0; x <= x1; x++) set.delete(key(x, z));
            parts.push(b(look[kind].mat, [COL * x0, +y0, COL * z0], [COL * (x1 + 1), +y1, COL * (z1 + 1)], { ...look[kind].opt, open: kind === 'roof' ? [] : ['down'] }));
        }
    }
    return parts;
}

const STONE = { headroom: 48, lid: 8, thick: 1,
    floor: { mat: 'stone', opt: { faces: { up: 'ashlar' } } },
    roof: { mat: 'stone', opt: { faces: { down: 'ashlar' } } },
    wall: { mat: 'stone', opt: {} } };
const CAVE = { headroom: 40, lid: 8, thick: 2, rough: true,
    floor: { mat: 'rock', opt: {} },
    roof: { mat: 'rock', opt: { faces: { up: 'moss' } } },
    wall: { mat: 'rock', opt: { faces: { up: 'moss' } } } };

// Mouth on the +z side of (-2, 2), east through two bends, out on the -z side of (1, -2).
const CAVE_CELLS = [[-2, 2, 48, 0], [-2, 1, 48, 0], [-1, 1, 48, 12], [0, 1, 36, 12], [1, 1, 24, 0],
                    [1, 0, 24, 12], [1, -1, 12, 12], [1, -2, 0, 0]];
// Doorway on the +z side of (1, 2), west down the first flight, the landing, north down the second.
const STAIR_CELLS = [[1, 2, 48, 0], [1, 1, 48, 0], [0, 1, 48, 12], [-1, 1, 36, 12], [-2, 1, 24, 0],
                     [-2, 0, 24, 12], [-2, -1, 12, 12], [-2, -2, 0, 0]];

const SPECS = [
    { name: 'bridge_cave', parts: [
        ...passage('bridge_cave', CAVE_CELLS, CAVE),
        // The outcrop round the mouth (x -80..-48, floor 48, face at z = 80), all in front of the
        // face: shoulders, an overhang, a mossy lump on top, boulders at the foot.
        b('rock', [-102, 0, 80], [-80, 89, 89]), b('rock', [-48, 0, 80], [-28, 85, 87]),
        b('rock', [-90, 89, 80], [-40, 101, 92]), b('rock', [-84, 101, 80], [-52, 107, 88], { faces: { up: 'moss' } }),
        b('moss', [-102, 89, 81], [-91, 90, 88]), b('moss', [-40, 101, 82], [-36, 102, 90]),
        b('rock', [-110, 0, 84], [-98, 13, 96]), b('rock', [-34, 0, 86], [-22, 9, 95]),
        // The far opening (x 16..48, floor 0, face at z = -80): a rough lip.
        b('rock', [8, 44, -84], [56, 51, -80]),
    ] },
    { name: 'bridge_stairs', parts: [
        ...passage('bridge_stairs', STAIR_CELLS, STONE),
        // The doorway (x 16..48, floor 48, face at z = 80): jambs from the ground, a lintel, a
        // stepped cap, a sill.
        b('ashlar', [10, 0, 80], [18, 92, 85]), b('ashlar', [46, 0, 80], [54, 92, 85]),
        b('ashlar', [8, 92, 80], [56, 100, 86]), b('ashlar', [10, 100, 80], [54, 104, 84]),
        b('ashlar', [28, 104, 80], [36, 108, 83]),
        b('ashlar', [18, 48, 80], [46, 49, 84]),
        // The dungeon end (x -80..-48, floor 0, at z = -80): a plain frame.
        b('ashlar', [-82, 0, -84], [-78, 48, -80]), b('ashlar', [-50, 0, -84], [-46, 48, -80]),
        b('ashlar', [-83, 44, -85], [-45, 52, -80]),
    ] },
    { name: 'exit_door', parts: [
        // Round the mouth (room side, z 16..22): plinths, jambs, a lintel under the 3 m ceiling, a keystone.
        b('ashlar', [-23, 0, 16], [-15, 4, 21]), b('ashlar', [15, 0, 16], [23, 4, 21]),
        b('stone', [-22, 4, 16], [-16, 42, 20]), b('stone', [16, 4, 16], [22, 42, 20]),
        b('ashlar', [-23, 42, 16], [23, 48, 21]), b('ashlar', [-3, 38, 17], [3, 48, 22]),
        // Corbels stepping in under the lintel: the mouth reads as an arch.
        b('stone', [-16, 36, 8], [-11, 42, 16]), b('stone', [11, 36, 8], [16, 42, 16]),
        b('stone', [-16, 31, 10], [-13, 36, 16]), b('stone', [13, 31, 10], [16, 36, 16]),
        // The back of the recess: a dark arch with its own frame and a sill.
        b('ashlar', [-16, 0, -16], [-10, 30, -12]), b('ashlar', [10, 0, -16], [16, 30, -12]),
        b('ashlar', [-16, 30, -16], [16, 36, -11]),
        b('void', [-10, 0, -16], [10, 30, -15]),
        b('ashlar', [-10, 0, -15], [10, 1, -11]),
        b('moss', [-16, 0, -12], [-12, 1, -8]), b('moss', [-22, 4, 19], [-19, 9, 20]),
    ] },
    { name: 'exit_door_leaf', parts: [
        b('darkplanks', [-10, 1, -15], [10, 30, -13], { grain: 'v' }),
        b('iron', [-10, 6, -13], [10, 8, -12]), b('iron', [-10, 22, -13], [10, 24, -12]),
        b('iron', [-11, 5, -15], [-10, 9, -13]), b('iron', [-11, 21, -15], [-10, 25, -13]),
        b('brass', [5, 13, -13], [7, 16, -12]),
    ] },
];

const built = [];
for (const spec of SPECS) {
    if (ONLY && !ONLY.includes(spec.name)) continue;
    built.push(await buildModel(spec));
}
return built;
