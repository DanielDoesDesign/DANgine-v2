// The DANgine prop set: 3D replacements for the 2D props plus world pieces, one art style.
// Run (hidden Blockbench, launch.ps1 -Hidden): node tools/blockbench/bb.mjs -f tools/blockbench/scripts/assets.js
// Only some: set globalThis.BB_ONLY = ['barrel', 'tree'] first (bb.mjs "globalThis.BB_ONLY=[...]").
//
// The style rules, shared by every model:
//  - cubes only, 16 units = 1 metre, and every cube edge is a whole number of units;
//  - 1 texel per unit: each face gets its own patch of the model's atlas, exactly its size,
//    so nothing is ever stretched (rotated cubes keep their sizes too);
//  - every patch is painted from one palette by a small set of material painters (planks, bark,
//    leaves, stone, metal, cloth...), with the same edge light/shade rule on every face.
// Output: game/sandbox/assets/models/bb/<name>.obj/.mtl/.png and tools/blockbench/models/<name>.bbmodel;
// weapons also save their .bbmodel (a `grip` bone at the origin holding every cube) next to the OBJ.
// @include lib.js


// A weapon: every cube in one bone `grip` (the hand, at the origin), so attack clips can move it.
const weapon = (name, parts) => ({ name, parts, bones: [{ name: 'grip', origin: [0, 0, 0] }], save: [`${OUT}/${name}.bbmodel`] });

// ---- the set -------------------------------------------------------------------------------
// +z (south) is the front: the side a prefab shows at yaw 0 (locks, carvings, signs, books face it).
const R = (n, f) => Array.from({ length: n }, (_, i) => f(i)).flat();
const SPECS = [
    // ---- replacements for the 2D props ----
    { name: 'barrel', parts: [
        b('planks', [-6, 0, -6], [6, 4, 6], { grain: 'v' }),
        b('planks', [-7, 4, -7], [7, 14, 7], { grain: 'v' }),
        b('planks', [-6, 14, -6], [6, 18, 6], { grain: 'v', faces: { up: 'darkplanks' } }),
        b('iron', [-7, 1, -7], [7, 2, 7]), b('iron', [-7, 16, -7], [7, 17, 7]),
        b('iron', [-8, 5, -8], [8, 6, 8]), b('iron', [-8, 12, -8], [8, 13, 8]),
    ] },
    { name: 'tree', parts: [
        b('bark', [-3, 0, -3], [3, 40, 3]),
        b('bark', [-5, 0, -2], [5, 3, 2]), b('bark', [-2, 0, -5], [2, 3, 5]),
        b('bark', [2, 26, -1], [12, 28, 1], { rot: [0, 0, 30], origin: [2, 26, 0], grain: 'h' }),
        b('leaves', [-18, 34, -18], [18, 50, 18]),
        b('leaves', [-14, 50, -14], [14, 61, 14]),
        b('leaves', [-8, 61, -8], [8, 68, 8]),
        b('leaves', [14, 37, -8], [22, 47, 6]), b('leaves', [-22, 39, -4], [-14, 49, 10]),
        b('leaves', [-6, 39, 14], [8, 49, 22]), b('leaves', [-4, 36, -22], [10, 46, -14]),
        b('leaves', [6, 52, 6], [16, 58, 16]), b('leaves', [-16, 51, -10], [-8, 57, 0]),
    ] },
    { name: 'dead_tree', parts: [
        b('deadwood', [-3, 0, -3], [3, 46, 3]),
        b('deadwood', [-5, 0, -2], [5, 2, 2]), b('deadwood', [-2, 0, -5], [2, 2, 5]),
        b('deadwood', [-2, 46, -2], [2, 58, 2], { rot: [0, 0, -14], origin: [0, 46, 0] }),
        b('deadwood', [-1, 30, -1], [1, 48, 1], { rot: [0, 0, -40], origin: [0, 30, 0] }),
        b('deadwood', [-1, 36, -1], [1, 52, 1], { rot: [0, 0, 42], origin: [0, 36, 0] }),
        b('deadwood', [-1, 22, -1], [1, 36, 1], { rot: [38, 0, 0], origin: [0, 22, 0] }),
        b('deadwood', [-1, 40, -1], [1, 50, 1], { rot: [-36, 0, 0], origin: [0, 40, 0] }),
        b('deadwood', [-1, 52, -1], [0, 60, 0], { rot: [0, 0, 30], origin: [0, 52, 0] }),
    ] },
    { name: 'rock', parts: [
        b('rock', [-10, 0, -8], [10, 10, 8]),
        b('rock', [-7, 10, -6], [6, 16, 5]),
        b('rock', [6, 0, -4], [14, 6, 6]), b('rock', [-14, 0, 2], [-8, 4, 8]),
        b('moss', [-6, 16, -5], [2, 17, 2]), b('moss', [-10, 10, -8], [-3, 11, -1]),
    ] },
    { name: 'grave', parts: [
        b('ashlar', [-7, 0, -9], [7, 2, -3]),
        b('ashlar', [-5, 2, -8], [5, 16, -4], { faces: { south: 'headstone' } }),
        b('ashlar', [-4, 16, -8], [4, 18, -4]), b('ashlar', [-2, 18, -8], [2, 19, -4]),
        b('turf', [-5, 0, -3], [5, 2, 9]),
        b('moss', [-7, 2, -9], [-4, 3, -8]),
    ] },
    { name: 'pillar', parts: [
        b('ashlar', [-7, 0, -7], [7, 4, 7]), b('ashlar', [-6, 4, -6], [6, 6, 6]),
        b('stone', [-5, 6, -5], [5, 34, 5]),
        b('ashlar', [-6, 34, -6], [6, 36, 6]), b('ashlar', [-7, 36, -7], [7, 40, 7]),
        b('moss', [-7, 4, 3], [-4, 5, 7]),
    ] },
    { name: 'reeds', parts: [
        ...[[-5, -3, 18], [-2, 2, 22], [1, -4, 15], [4, 1, 20], [-6, 4, 12], [6, -2, 16], [0, 0, 24], [-3, -6, 14], [3, 5, 17], [7, 4, 11], [-8, -1, 10]]
            .flatMap(([x, z, hh], i) => [b('reed', [x, 0, z], [x + 1, hh, z + 1]), ...(i % 2 === 0 ? [b('cattail', [x - 0.5, hh - 6, z - 0.5], [x + 1.5, hh - 1, z + 1.5])] : [])]),
        b('reed', [-1, 0, 3], [0, 12, 4], { rot: [0, 0, 24], origin: [-0.5, 0, 3.5] }),
        b('reed', [2, 0, -1], [3, 13, 0], { rot: [-22, 0, 0], origin: [2.5, 0, -0.5] }),
        b('reed', [-4, 0, 0], [-3, 11, 1], { rot: [18, 0, -10], origin: [-3.5, 0, 0.5] }),
    ] },
    { name: 'gem', parts: [
        b('gem', [-2, 2, -2], [2, 6, 2], { rot: [0, 45, 0] }),
        b('gem', [-1.5, 2.5, -1.5], [1.5, 5.5, 1.5]),
        b('gem', [-1, 6, -1], [1, 8, 1], { rot: [0, 45, 0] }), b('gem', [-1, 0, -1], [1, 2, 1], { rot: [0, 45, 0] }),
    ] },
    { name: 'potion', parts: [
        b('potion', [-2, 0, -2], [2, 5, 2]),
        b('glass', [-1.5, 5, -1.5], [1.5, 6, 1.5]), b('glass', [-1, 6, -1], [1, 8, 1]),
        b('planks', [-1, 8, -1], [1, 9, 1]),
        b('cloth', [-2.5, 2, -2.5], [2.5, 3, 2.5], { pal: 'ochre' }),
    ] },
    { name: 'quiver', parts: [
        ...[b('leather', [-2, 0, -2], [2, 11, 2]), b('brass', [-2.5, 2, -2.5], [2.5, 3, 2.5]), b('brass', [-2.5, 8, -2.5], [2.5, 9, 2.5]),
            b('planks', [-1.5, 11, -1], [-0.5, 15, 0]), b('planks', [0.5, 11, 0], [1.5, 16, 1]), b('planks', [-0.5, 11, 1], [0.5, 14, 2]),
            b('feather', [-1.5, 15, -1.5], [-0.5, 18, 0.5]), b('feather', [0.5, 16, -0.5], [1.5, 19, 1.5]), b('feather', [-0.5, 14, 0.5], [0.5, 17, 2.5])]
            .map((p) => ({ ...p, rot: [14, 0, 8], origin: [0, 0, 0] })),
    ] },
    { name: 'chest', parts: [
        b('planks', [-7, 0, -5], [7, 8, 5], { grain: 'h' }),
        b('darkplanks', [-7, 8, -5], [7, 12, 5], { grain: 'h' }),
        b('iron', [-6, 0, -6], [-4, 13, 6]), b('iron', [4, 0, -6], [6, 13, 6]),
        b('brass', [-1, 6, 5], [1, 9, 6]),
    ] },
    // The chest once opened (not a prefab: the chest swaps to it): walls round a pile of treasure,
    // the lid (with its straps) tipped back past upright on its back edge.
    { name: 'chest_open', parts: [
        b('planks', [-7, 0, -5], [7, 2, 5], { grain: 'h' }),
        b('planks', [-7, 2, -5], [-6, 8, 5], { grain: 'h' }), b('planks', [6, 2, -5], [7, 8, 5], { grain: 'h' }),
        b('planks', [-6, 2, 4], [6, 8, 5], { grain: 'h' }), b('planks', [-6, 2, -5], [6, 8, -4], { grain: 'h' }),
        b('brass', [-6, 2, -4], [6, 6, 4]), b('brass', [-3, 6, -2], [3, 7, 2]),
        b('iron', [-6, 0, -6], [-4, 8, 6]), b('iron', [4, 0, -6], [6, 8, 6]),
        b('brass', [-1, 6, 5], [1, 8, 6]),
        b('darkplanks', [-7, 8, -5], [7, 12, 5], { rot: [-100, 0, 0], origin: [0, 8, -5], grain: 'h' }),
        b('iron', [-6, 8, -6], [-4, 13, 6], { rot: [-100, 0, 0], origin: [0, 8, -5] }),
        b('iron', [4, 8, -6], [6, 13, 6], { rot: [-100, 0, 0], origin: [0, 8, -5] }),
    ] },
    // ---- world pieces ----
    { name: 'crate', parts: [
        b('planks', [-6, 1, -6], [6, 13, 6], { grain: 'h' }),
        ...R(4, (i) => { const x = i % 2 ? 5 : -7, z = i < 2 ? -7 : 5; return [b('darkplanks', [x, 0, z], [x + 2, 14, z + 2])]; }),
        ...R(4, (i) => { const y = i % 2 ? 12 : 0, z = i < 2 ? -7 : 5; return [b('darkplanks', [-5, y, z], [5, y + 2, z + 2])]; }),
        ...R(4, (i) => { const y = i % 2 ? 12 : 0, x = i < 2 ? -7 : 5; return [b('darkplanks', [x, y, -5], [x + 2, y + 2, 5])]; }),
    ] },
    { name: 'fence', parts: [
        b('darkplanks', [-15, 0, -1.5], [-12, 18, 1.5]), b('darkplanks', [12, 0, -1.5], [15, 18, 1.5]),
        b('darkplanks', [-15.5, 18, -2], [-11.5, 19, 2]), b('darkplanks', [11.5, 18, -2], [15.5, 19, 2]),
        b('planks', [-12, 6, -1], [12, 9, 1], { grain: 'h' }), b('planks', [-12, 13, -1], [12, 16, 1], { grain: 'h' }),
    ] },
    { name: 'cart', parts: [
        b('planks', [-10, 8, -14], [10, 10, 14], { grain: 'h' }),
        b('planks', [-11, 8, -14], [-10, 16, 14], { grain: 'h' }), b('planks', [10, 8, -14], [11, 16, 14], { grain: 'h' }),
        b('planks', [-10, 10, 13], [10, 16, 14], { grain: 'h' }), b('planks', [-10, 10, -14], [10, 15, -13], { grain: 'h' }),
        b('iron', [-14, 6, -1], [14, 8, 1]),
        ...[-14, 12].flatMap((x) => [
            b('darkplanks', [x, 0, -4], [x + 2, 14, 4]), b('darkplanks', [x, 2, 4], [x + 2, 12, 6]), b('darkplanks', [x, 2, -6], [x + 2, 12, -4]),
            b('darkplanks', [x, 4, 6], [x + 2, 10, 7]), b('darkplanks', [x, 4, -7], [x + 2, 10, -6]),
            b('iron', [x < 0 ? x - 1 : x + 2, 5, -2], [x < 0 ? x : x + 3, 9, 2]),
        ]),
        b('planks', [-8, 9, -28], [-6, 11, -14], { grain: 'h' }), b('planks', [6, 9, -28], [8, 11, -14], { grain: 'h' }),
        b('hay', [-9, 10, -2], [9, 15, 12]),
        b('planks', [-4, 10, -12], [4, 14, -4], { faces: { up: 'darkplanks' } }),
    ] },
    { name: 'lamppost', parts: [
        b('ashlar', [-4, 0, -4], [4, 3, 4]),
        b('iron', [-1, 3, -1], [1, 44, 1]), b('iron', [-2, 3, -2], [2, 6, 2]),
        b('iron', [1, 42, -1], [10, 44, 1]),
        b('iron', [7.5, 38, -0.5], [8.5, 42, 0.5]),
        b('iron', [5, 37, -3], [11, 38, 3]), b('lamp', [6, 31, -2], [10, 37, 2]), b('iron', [5, 30, -3], [11, 31, 3]),
        b('iron', [7, 38, -1], [9, 39, 1]),
    ] },
    { name: 'signpost', parts: [
        b('darkplanks', [-1.5, 0, -1.5], [1.5, 32, 1.5]), b('darkplanks', [-2, 32, -2], [2, 33, 2]),
        b('sign', [-3, 23, 1.5], [15, 28, 2.5]), b('planks', [15, 24, 1.5], [17, 27, 2.5], { grain: 'h' }),
        b('sign', [-15, 16, 1.5], [3, 21, 2.5], { rot: [0, -12, 0], origin: [0, 18, 2] }),
        b('planks', [-17, 17, 1.5], [-15, 20, 2.5], { rot: [0, -12, 0], origin: [0, 18, 2], grain: 'h' }),
        b('turf', [-4, 0, -4], [4, 1, 4]),
    ] },
    { name: 'campfire', parts: [
        b('ash', [-5, 0, -5], [5, 1, 5]),
        ...R(8, (i) => { const a = (i * Math.PI) / 4, x = Math.round(Math.cos(a) * 8), z = Math.round(Math.sin(a) * 8); return [b('rock', [x - 2, 0, z - 2], [x + 2, 3, z + 2], { rot: [0, i * 45 + 10, 0] })]; }),
        b('bark', [-1.5, 1, -7], [1.5, 4, 7], { rot: [0, 45, 0], grain: 'h' }),
        b('bark', [-1.5, 1, -7], [1.5, 4, 7], { rot: [0, -45, 0], grain: 'h' }),
        ...[[20, 0], [-20, 0], [0, 20], [0, -20]].map(([rx, rz], i) => {
            const x = rz ? (rz > 0 ? 4 : -4) : 0, z = rx ? (rx > 0 ? -4 : 4) : 0;
            return b('bark', [x - 1, 0, z - 1], [x + 1, 13, z + 1], { rot: [rx, 0, rz], origin: [x, 0, z] });
        }),
        b('flame', [-3, 2, -3], [3, 7, 3], { rot: [0, 45, 0] }),
        b('flame', [-2, 6, -2], [2, 11, 2]), b('flame', [-1, 10, -1], [1, 14, 1], { rot: [0, 45, 0] }),
    ] },
    { name: 'bench', parts: [
        b('planks', [-14, 8, -4], [14, 10, 4], { grain: 'h' }),
        b('darkplanks', [-12, 0, -3], [-10, 8, 3]), b('darkplanks', [10, 0, -3], [12, 8, 3]),
        b('darkplanks', [-10, 3, -1], [10, 5, 1]),
        b('darkplanks', [-12, 10, -4], [-10, 20, -3]), b('darkplanks', [10, 10, -4], [12, 20, -3]),
        b('planks', [-14, 14, -5], [14, 19, -4], { grain: 'h' }),
    ] },
    { name: 'table', parts: [
        b('planks', [-12, 14, -8], [12, 16, 8], { grain: 'h' }),
        b('darkplanks', [-10, 11, -6], [10, 14, 6]),
        ...[[-11, -7], [9, -7], [-11, 5], [9, 5]].map(([x, z]) => b('darkplanks', [x, 0, z], [x + 2, 11, z + 2])),
        b('iron', [-6, 16, -2], [-2, 17, 2]),
        b('planks', [2, 16, -4], [5, 20, -1], { grain: 'v' }), b('planks', [5, 17, -3], [6, 19, -2]),
        b('bone', [6, 16, 3], [7, 20, 4]), b('flame', [6, 20, 3], [7, 22, 4]),
    ] },
    { name: 'anvil', parts: [
        b('bark', [-6, 0, -6], [6, 8, 6]),
        b('iron', [-5, 8, -3], [5, 10, 3]), b('iron', [-3, 10, -2], [3, 13, 2]),
        b('iron', [-7, 13, -3], [7, 17, 3]),
        b('iron', [7, 14, -1.5], [11, 16, 1.5]), b('iron', [11, 14.5, -0.5], [13, 15.5, 0.5]),
        b('darkplanks', [-6, 17, 0], [2, 18, 1], { grain: 'h' }), b('iron', [-8, 17, -1], [-5, 19, 2]),
    ] },
    { name: 'haybale', parts: [
        b('hay', [-10, 0, -7], [10, 12, 7]),
        b('rope', [-5, 0, -8], [-4, 13, 8]), b('rope', [4, 0, -8], [5, 13, 8]),
        b('hay', [-3, 12, -3], [4, 13, 2]),
    ] },
    { name: 'bush', parts: [
        b('leaves', [-9, 0, -8], [9, 10, 8]), b('leaves', [-6, 10, -5], [5, 15, 6]),
        b('leaves', [5, 2, -10], [11, 9, -3]), b('leaves', [-12, 1, 1], [-6, 8, 7]),
        ...[[9, 6, -2], [4, 9, 8], [-3, 13, 6], [-9, 5, -5], [2, 15, -1], [-12, 4, 3]].map(([x, y, z]) => b('berry', [x, y, z], [x + 1, y + 1, z + 1])),
    ] },
    { name: 'mushroom', parts: [
        b('bone', [-3, 0, -3], [3, 12, 3]), b('bone', [-4, 8, -4], [4, 9, 4]),
        b('cap', [-9, 12, -9], [9, 17, 9]), b('cap', [-6, 17, -6], [6, 19, 6]),
        b('bone', [8, 0, 4], [10, 4, 6]), b('cap', [7, 4, 3], [11, 6, 7]),
        b('bone', [-11, 0, -7], [-10, 3, -6]), b('cap', [-12, 3, -8], [-9, 4, -5]),
    ] },
    { name: 'logpile', parts: [
        ...[[-8, 0, 0], [-4, 0, 1], [0, 0, -1], [4, 0, 0], [-6, 4, 1], [-2, 4, 0], [2, 4, -1], [-4, 8, 0], [0, 8, 1], [-2, 12, 0]]
            .map(([x, y, dz]) => b('bark', [x, y, -10 + dz], [x + 4, y + 4, 10 + dz], { grain: 'h', faces: { north: 'rings', south: 'rings' } })),
    ] },
    { name: 'cauldron', parts: [
        ...[[-6, -6], [4, -6], [-6, 4], [4, 4]].map(([x, z]) => b('iron', [x, 0, z], [x + 2, 3, z + 2])),
        b('iron', [-7, 3, -7], [7, 12, 7]),
        b('iron', [-8, 12, -8], [8, 14, -6]), b('iron', [-8, 12, 6], [8, 14, 8]),
        b('iron', [-8, 12, -6], [-6, 14, 6]), b('iron', [6, 12, -6], [8, 14, 6]),
        b('brew', [-6, 12, -6], [6, 13, 6]),
        b('brew', [2, 13, -2], [3, 14, -1]), b('brew', [-3, 13, 1], [-1, 14, 3]),
    ] },
    { name: 'bookshelf', parts: [
        b('planks', [-12, 0, -4], [-10, 32, 4]), b('planks', [10, 0, -4], [12, 32, 4]),
        b('planks', [-12, 32, -4], [12, 34, 4], { grain: 'h' }), b('darkplanks', [-10, 0, -4], [10, 32, -3]),
        b('planks', [-10, 0, -3], [10, 2, 4], { grain: 'h' }), b('planks', [-10, 11, -3], [10, 12, 4], { grain: 'h' }),
        b('planks', [-10, 21, -3], [10, 22, 4], { grain: 'h' }),
        ...(() => {
            const rnd = rng(77), out = [], pals = ['red', 'blue', 'green', 'leather', 'ochre'];
            for (const y0 of [2, 12, 22]) {
                for (let x = -10; x < 10;) {
                    const w = Math.min(10 - x, 1 + Math.floor(rnd() * 3)), hh = Math.min(y0 === 22 ? 9 : 8, 5 + Math.floor(rnd() * 4));
                    if (rnd() < 0.12 && x > -9) { x += 1; continue; } // a gap
                    out.push(b('book', [x, y0, -3], [x + w, y0 + hh, 2], { pal: pals[Math.floor(rnd() * pals.length)] }));
                    x += w;
                }
            }
            return out;
        })(),
    ] },
    { name: 'banner', parts: [
        b('darkplanks', [-1, 0, -1], [1, 42, 1]), b('brass', [-1.5, 42, -1.5], [1.5, 44, 1.5]),
        b('darkplanks', [-9, 37, 1], [9, 39, 3], { grain: 'h' }),
        b('banner', [-7, 15, 1], [7, 37, 2], { pal: 'red' }),
        b('cloth', [-7, 11, 1], [-1, 15, 2], { pal: 'red' }), b('cloth', [1, 11, 1], [7, 15, 2], { pal: 'red' }),
        b('turf', [-4, 0, -4], [4, 1, 4]),
    ] },
    { name: 'bucket', parts: [
        b('planks', [-4, 0, -4], [4, 7, 4], { grain: 'v', faces: { up: 'water' } }),
        b('iron', [-4.5, 1, -4.5], [4.5, 2, 4.5]), b('iron', [-4.5, 5, -4.5], [4.5, 6, 4.5]),
        b('iron', [-5, 6, -0.5], [-4, 11, 0.5]), b('iron', [4, 6, -0.5], [5, 11, 0.5]), b('iron', [-5, 11, -0.5], [5, 12, 0.5]),
    ] },
    // ---- weapons: the grip is at the origin, blades point up +y (bow string and arrow fletching: +z) ----
    weapon('dagger', [
        b('brass', [-1, -3, -1], [1, -2, 1]), b('leather', [-1, -2, -1], [1, 1, 1]),
        b('brass', [-2.5, 1, -1], [2.5, 2, 1]),
        b('blade', [-1, 2, -0.5], [1, 7, 0.5]), b('blade', [-0.5, 7, -0.5], [0.5, 8, 0.5]),
    ]),
    weapon('sword', [
        b('brass', [-1.5, -5, -1.5], [1.5, -3, 1.5]), b('leather', [-1, -3, -1], [1, 2, 1]),
        b('brass', [-3.5, 2, -1], [3.5, 3, 1]), b('brass', [-1.5, 1, -1.5], [1.5, 2, 1.5]),
        b('blade', [-1.5, 3, -0.5], [1.5, 13, 0.5]),
        b('blade', [-1, 13, -0.5], [1, 14, 0.5]), b('blade', [-0.5, 14, -0.5], [0.5, 15, 0.5]),
    ]),
    weapon('axe', [
        b('planks', [-1, -6, -1], [1, 12, 1], { grain: 'v' }), b('leather', [-1.5, -6, -1.5], [1.5, -1, 1.5]),
        b('iron', [-1.5, 8, -1.5], [1.5, 12, 1.5]), b('iron', [-3.5, 9, -1], [-1.5, 11, 1]),
        b('iron', [1, 7, -0.5], [5, 13, 0.5]), b('blade', [5, 6, -0.5], [6, 14, 0.5]),
    ]),
    weapon('hammer', [
        b('planks', [-1, -6, -1], [1, 10, 1], { grain: 'v' }), b('leather', [-1.5, -6, -1.5], [1.5, -1, 1.5]),
        b('brass', [-1.5, 9, -1.5], [1.5, 10, 1.5]),
        b('iron', [-5, 10, -2.5], [5, 15, 2.5]),
        b('blade', [-6, 10.5, -2], [-5, 14.5, 2]), b('blade', [5, 10.5, -2], [6, 14.5, 2]),
    ]),
    weapon('bow', [
        b('darkplanks', [-1, -3, -1], [1, 3, 1]), b('leather', [-1.5, -2, -1.5], [1.5, 1, 1.5]),
        ...[1, -1].flatMap((sgn) => [[3, 7, -1], [7, 10, 0], [10, 12, 1], [12, 13, 2]].map(([y0, y1, z0]) => {
            const lo = sgn > 0 ? y0 : -y1, hi = sgn > 0 ? y1 : -y0;
            return b('planks', [-0.5, lo, z0], [0.5, hi, z0 + 2], { grain: 'v' });
        })),
        b('rope', [-0.5, -12, 4], [0.5, 12, 5]),
    ]),
    weapon('arrow', [ // flies tip first along -z, centred on the origin
        b('planks', [-0.5, -0.5, -5], [0.5, 0.5, 6], { grain: 'h' }),
        b('iron', [-1, -1, -7], [1, 1, -5]), b('blade', [-0.5, -0.5, -8], [0.5, 0.5, -7]),
        b('feather', [-0.5, -1.5, 3], [0.5, 1.5, 6]), b('feather', [-1.5, -0.5, 3], [1.5, 0.5, 6]),
    ]),
    // ---- dungeon gates (backs at z = 0 against the wall, fronts toward +z) ----
    { name: 'dungeon_gate', parts: [
        b('stone', [-22, 0, 0], [-16, 48, 8]), b('stone', [16, 0, 0], [22, 48, 8]),
        b('stone', [-22, 48, 0], [22, 56, 8]), b('ashlar', [-24, 56, 0], [24, 58, 9]),
        b('ashlar', [-23, 0, 8], [-15, 3, 10]), b('ashlar', [15, 0, 8], [23, 3, 10]),
        b('void', [-16, 0, 0], [16, 48, 1]),
        ...[-14, -10, -6, -2, 2, 6, 10, 14].flatMap((x) => [b('iron', [x - 0.5, 36, 3], [x + 0.5, 48, 4]), b('iron', [x - 0.5, 35, 3], [x + 0.5, 36, 4])]),
        b('iron', [-16, 44, 2], [16, 45, 4]), b('iron', [-16, 38, 2], [16, 39, 4]),
        b('brass', [-8, 50, 8], [8, 54, 9]),
        b('ashlar', [-18, 0, 8], [18, 2, 13]),
        ...[-19, 19].flatMap((x) => [b('iron', [x - 1.5, 28, 8], [x + 1.5, 30, 12]), b('iron', [x - 1, 30, 10], [x + 1, 31, 12]),
                                     b('flame', [x - 1, 31, 10], [x + 1, 35, 12])]),
        b('moss', [-22, 0, 7], [-17, 6, 8]), b('moss', [18, 40, 7], [22, 47, 8]),
    ] },
    { name: 'gate_panel', parts: [
        b('iron', [-3, 0, 0], [3, 2, 3]), b('iron', [-1, 2, 0.5], [1, 14, 2.5]),
        b('iron', [-7, 14, 0], [7, 32, 3]),
        b('brass', [-7, 31, 3], [7, 32, 4]), b('brass', [-7, 14, 3], [7, 15, 4]),
        b('brass', [-7, 15, 3], [-6, 31, 4]), b('brass', [6, 15, 3], [7, 31, 4]),
        b('screen', [-5, 23, 3], [5, 30, 4]),
        b('brass', [-6, 17, 3], [6, 18, 4]),
        b('iron', [-3, 32, 0], [3, 33, 2]),
    ] },
    { name: 'gate_button', parts: [ // centred on its own origin, back at z = 0
        b('iron', [-1.5, -1.5, 0], [1.5, 1.5, 1]), b('brass', [-1, -1, 1], [1, 1, 2]),
    ] },
    { name: 'gate_lamp', parts: [
        b('iron', [-2, 0, 0], [2, 1, 2]), b('lamp', [-1.5, 1, 0], [1.5, 4, 2]), b('iron', [-2, 4, 0], [2, 5, 2]),
    ] },
];

const built = [];
for (const spec of SPECS) {
    if (ONLY && !ONLY.includes(spec.name)) continue;
    built.push(await buildModel(spec));
}
return built;
