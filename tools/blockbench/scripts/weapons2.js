// More weapons, in the prop set's style (see assets.js: cubes only, whole-unit sizes, 1 texel per unit,
// one palette). Each is rigged like the first six: every cube in one bone `grip` at the origin (the hand),
// so attack clips (game/sandbox/assets/anims/weapon_attacks.bbmodel) can move it.
// Held weapons point up +y from the grip; the crossbow points forward along -z (like the arrow).
// Run (hidden Blockbench): node tools/blockbench/bb.mjs -f tools/blockbench/scripts/weapons2.js
// Only some: node tools/blockbench/bb.mjs "globalThis.BB_ONLY=['mace']" first (null again after).
// Output: game/sandbox/assets/models/bb/<name>.obj/.mtl/.png/.bbmodel and tools/blockbench/models/<name>.bbmodel.
// @include lib.js

const weapon = (name, parts) => ({ name, parts, bones: [{ name: 'grip', origin: [0, 0, 0] }], save: [`${OUT}/${name}.bbmodel`] });
const wrap = (y0, y1, r = 1.5) => b('leather', [-r, y0, -r], [r, y1, r]);
const band = (y, r = 1.5, mat = 'iron') => b(mat, [-r, y, -r], [r, y + 1, r]);

const WEAPONS2 = [
    // Spear: a long ash shaft, a leaf blade, an iron butt cap. Held a third of the way up.
    weapon('spear', [
        b('planks', [-1, -14, -1], [1, 22, 1], { grain: 'v' }), wrap(-3, 3),
        band(-15), band(21, 1.5, 'brass'),
        b('iron', [-1, 22, -1], [1, 24, 1]),
        b('blade', [-1.5, 24, -0.5], [1.5, 25, 0.5]), b('blade', [-2, 25, -0.5], [2, 29, 0.5]), b('blade', [-1, 29, -0.5], [1, 31, 0.5]), b('blade', [-0.5, 31, -0.5], [0.5, 33, 0.5]),
    ]),
    // Mace: a flanged iron head with a spike on a short haft.
    weapon('mace', [
        b('planks', [-1, -5, -1], [1, 9, 1], { grain: 'v' }), wrap(-5, 0), band(-6),
        b('brass', [-1.5, 8, -1.5], [1.5, 9, 1.5]),
        b('iron', [-2, 9, -2], [2, 15, 2]),
        b('iron', [-4, 10, -1], [4, 14, 1]), b('iron', [-1, 10, -4], [1, 14, 4]),
        b('blade', [-1, 15, -1], [1, 16, 1]), b('blade', [-0.5, 16, -0.5], [0.5, 18, 0.5]),
    ]),
    // Greatsword: a long two-hand grip, a wide guard, a broad blade nearly twice the sword's.
    weapon('greatsword', [
        b('brass', [-1.5, -9, -1.5], [1.5, -7, 1.5]), b('leather', [-1, -7, -1], [1, 2, 1]),
        b('brass', [-6, 2, -1], [6, 4, 1]), b('brass', [-7, 3, -1], [-6, 5, 1]), b('brass', [6, 3, -1], [7, 5, 1]),
        b('iron', [-1.5, 4, -0.5], [1.5, 7, 0.5]),
        b('blade', [-2, 7, -0.5], [2, 25, 0.5]),
        b('blade', [-1.5, 25, -0.5], [1.5, 27, 0.5]), b('blade', [-0.5, 27, -0.5], [0.5, 29, 0.5]),
    ]),
    // Halberd: an axe blade and a back hook on a long dark pole, a spike on top.
    weapon('halberd', [
        b('darkplanks', [-1, -16, -1], [1, 22, 1], { grain: 'v' }), wrap(-3, 2), band(-17),
        b('iron', [-1.5, 16, -1.5], [1.5, 22, 1.5]),
        b('iron', [1.5, 17, -0.5], [3.5, 21, 0.5]), b('blade', [3.5, 15, -0.5], [6.5, 23, 0.5]), b('blade', [6.5, 14, -0.5], [7.5, 24, 0.5]),
        b('iron', [-4.5, 18, -0.5], [-1.5, 20, 0.5]), b('blade', [-6.5, 17, -0.5], [-4.5, 19, 0.5]), b('blade', [-7.5, 15, -0.5], [-6.5, 18, 0.5]),
        b('blade', [-1, 22, -0.5], [1, 27, 0.5]), b('blade', [-0.5, 27, -0.5], [0.5, 30, 0.5]),
    ]),
    // Scythe: a long snath with a side handle, the blade sweeping out to the left and curling down.
    weapon('scythe', [
        b('planks', [-1, -14, -1], [1, 22, 1], { grain: 'v' }), wrap(-3, 2),
        b('darkplanks', [1, 6, -0.5], [5, 7, 0.5], { grain: 'h' }), b('leather', [4, 6, -1], [6, 9, 1]),
        b('iron', [-1.5, 19, -1.5], [1.5, 23, 1.5]),
        b('blade', [-12, 20, -0.5], [-1, 22, 0.5]), b('metal', [-10, 22, -0.5], [-2, 23, 0.5]),
        b('blade', [-16, 18, -0.5], [-12, 21, 0.5]), b('blade', [-18, 15, -0.5], [-16, 19, 0.5]), b('blade', [-19, 13, -0.5], [-18, 16, 0.5]),
    ]),
    // Crossbow: points forward (-z); the hand grip under the stock at the origin, a steel prod, a loaded bolt.
    weapon('crossbow', [
        b('leather', [-1, -3, -1], [1, 2, 1]),
        b('darkplanks', [-1, 2, -12], [1, 4, 4], { grain: 'h' }),
        b('planks', [-1.5, -1, 4], [1.5, 4, 10], { grain: 'h' }),
        b('iron', [-0.5, 0, 1], [0.5, 2, 2]),
        b('iron', [-2, 2, -14], [2, 4, -12]),
        b('metal', [-6, 3, -12], [6, 4, -10]), b('metal', [-9, 3, -11], [-6, 4, -9]), b('metal', [6, 3, -11], [9, 4, -9]),
        b('rope', [-8, 3, -8], [8, 4, -7]),
        b('planks', [-0.5, 4, -11], [0.5, 5, -2], { grain: 'h' }), b('blade', [-0.5, 4, -13], [0.5, 5, -11]),
        b('feather', [-0.5, 4, -4], [0.5, 6, -2]),
    ]),
    // War pick: a hammer face on one side, a long curved spike on the other.
    weapon('war_pick', [
        b('planks', [-1, -6, -1], [1, 12, 1], { grain: 'v' }), wrap(-6, -1),
        b('iron', [-1.5, 10, -1.5], [1.5, 14, 1.5]),
        b('iron', [-4.5, 10.5, -1], [-1.5, 13.5, 1]),
        b('metal', [1.5, 11, -0.5], [6.5, 13, 0.5]), b('blade', [6.5, 10, -0.5], [8.5, 12, 0.5]), b('blade', [8.5, 8, -0.5], [9.5, 11, 0.5]),
    ]),
    // Quarterstaff: a long pole held in the middle, iron-shod ends, wrapped grips.
    weapon('quarterstaff', [
        b('planks', [-1, -20, -1], [1, 20, 1], { grain: 'v' }),
        band(-21), band(-22), band(20), band(21),
        wrap(-2, 2), band(-12, 1.5, 'brass'), band(11, 1.5, 'brass'),
    ]),
    // Throwing knife: small and plain, a pommel, no guard.
    weapon('throwing_knife', [
        b('iron', [-1, -3, -0.5], [1, -2, 0.5]),
        b('leather', [-0.5, -2, -0.5], [0.5, 1, 0.5]),
        b('blade', [-1, 1, -0.5], [1, 5, 0.5]), b('blade', [-0.5, 5, -0.5], [0.5, 7, 0.5]),
    ]),
    // Flail: a short handle, three chain links, a spiked ball (shown hanging straight up, as held ready).
    weapon('flail', [
        b('planks', [-1, -5, -1], [1, 6, 1], { grain: 'v' }), wrap(-5, 0), band(-6),
        b('iron', [-1.5, 6, -1.5], [1.5, 7, 1.5]),
        b('metal', [-0.5, 7, -1], [0.5, 9, 1]), b('metal', [-1, 9, -0.5], [1, 11, 0.5]), b('metal', [-0.5, 11, -1], [0.5, 13, 1]),
        b('iron', [-2, 13, -2], [2, 17, 2]),
        b('blade', [-3, 14.5, -0.5], [3, 15.5, 0.5]), b('blade', [-0.5, 14.5, -3], [0.5, 15.5, 3]), b('blade', [-0.5, 17, -0.5], [0.5, 18, 0.5]),
    ]),
    // Staff: a dark staff with brass prongs holding a glowing gem; it shoots.
    weapon('staff', [
        b('darkplanks', [-1, -16, -1], [1, 18, 1], { grain: 'v' }), wrap(-3, 2), band(-17),
        b('brass', [-1.5, 17, -1.5], [1.5, 19, 1.5]),
        b('brass', [-3, 19, -0.5], [-2, 25, 0.5]), b('brass', [2, 19, -0.5], [3, 25, 0.5]),
        b('brass', [-0.5, 19, -3], [0.5, 25, -2]), b('brass', [-0.5, 19, 2], [0.5, 25, 3]),
        b('gem', [-2, 20, -2], [2, 24, 2], { rot: [0, 45, 0] }), b('gem', [-1, 24, -1], [1, 26, 1]),
    ]),
];

const built = [];
for (const spec of WEAPONS2) {
    if (ONLY && !ONLY.includes(spec.name)) continue;
    built.push(await buildModel(spec));
}
return built;
