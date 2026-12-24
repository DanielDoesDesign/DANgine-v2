// The weapon attack animation library: game/sandbox/assets/anims/weapon_attacks.bbmodel.
// A neutral stand-in weapon (a plain short blade) in bone `grip`, and many clips that move `grip`.
// Any weapon rigged the same way (every model in models/bb has its cubes in a `grip` bone) can play them.
// Run (hidden Blockbench): node tools/blockbench/bb.mjs -f tools/blockbench/scripts/attacks.js
//
// Frame: the view model's. x right, y up, -z away from the player (into the screen); the grip at
// its rest place is the origin and the weapon points up +y. Keys are offsets from that rest pose:
// positions in units (16 per metre, at the weapon's full size, before the view model shrinks it),
// rotations in degrees, Blockbench's Euler order (three.js 'ZYX': x is applied first, then y, then z).
// So rot x -90 points the blade forward, rot y + turns it to the left, rot z + tips it to the left.
//
// Every attack: anticipation (wind-up), strike, follow-through, recover. A timeline keyframe marks
// the impact: script `hit` (melee) or `release` (ranged: the arrow / bolt / spell / knife leaves).
// jab_left is authored for a left hand: play it on a grip mirrored in x (or read it as a cross).
// @include lib.js

// k(time, pos, rot, interp): one key for both tracks.
const k = (t, pos, rot, interp = 'catmullrom') => ({ t, pos, rot, interp });
const REST = [0, 0, 0];
// clip(name, length, keys, events, opts): every key moves grip's position and rotation.
function clip(name, length, keys, events = [], o = {}) {
    const pos = keys.map((q) => [q.t, q.pos, q.interp]);
    const rot = keys.map((q) => [q.t, q.rot, q.interp]);
    const bones = { grip: { pos, rot, ...(o.scale ? { scale: o.scale } : {}) } };
    return { name, length, loop: o.loop || 'once', bones, events };
}
// Mirror a clip left <-> right (x positions, y and z rotations flip sign).
function mirror(name, c) {
    const m = (v) => [-v[0], v[1], v[2]], r = (v) => [v[0], -v[1], -v[2]];
    const g = c.bones.grip;
    return { ...c, name, bones: { grip: { pos: g.pos.map(([t, v, i]) => [t, m(v), i]), rot: g.rot.map(([t, v, i]) => [t, r(v), i]) } } };
}

const slashRight = clip('slash_right', 0.55, [
    k(0, REST, REST),
    k(0.15, [5, 2, 3], [-20, -75, -25]),                // cocked up and to the right
    k(0.21, [3, 1, -3], [-75, -40, -15], 'linear'),     // whips in
    k(0.25, [0, 0, -6], [-85, 0, -10], 'linear'),       // across the middle: hit
    k(0.31, [-5, -1, -3], [-80, 60, 10]),
    k(0.38, [-6, -2, -1], [-70, 75, 15]),               // follow-through, out to the left
    k(0.55, REST, REST),
], [[0.25, 'hit']]);

const CLIPS = [
    clip('idle_sway', 2.4, [
        k(0, REST, REST), k(0.6, [0.2, 0.4, 0], [1, 0, -1]), k(1.2, [0, 0.6, 0], REST),
        k(1.8, [-0.2, 0.3, 0], [-1, 0, 1]), k(2.4, REST, REST),
    ], [], { loop: 'loop' }),
    clip('equip', 0.45, [
        k(0, [2, -12, 3], [50, 0, -30]), k(0.3, [0, 0.6, -0.4], [-5, 0, 3]), k(0.45, REST, REST),
    ]),
    clip('unequip', 0.35, [
        k(0, REST, REST), k(0.12, [0, 1, 0], [-6, 0, 2]), k(0.35, [2, -12, 3], [50, 0, -30]),
    ], [], { loop: 'hold' }),

    // ---- blades: slashes and stabs ----
    slashRight,
    mirror('slash_left', slashRight),
    clip('rising_slash', 0.6, [
        k(0, REST, REST),
        k(0.15, [4, -5, 1], [-150, -30, -10]),              // low on the right, point down
        k(0.22, [2, -2, -3], [-110, -10, 0], 'linear'),
        k(0.28, [0, 1, -5], [-80, 15, 10], 'linear'),       // hit on the way up
        k(0.36, [-3, 5, -3], [-20, 30, 20]),                // finishes high on the left
        k(0.6, REST, REST),
    ], [[0.28, 'hit']]),
    clip('stab', 0.42, [
        k(0, REST, REST),
        k(0.1, [1, -1, 4], [-80, 0, -5], 'linear'),         // drawn back, point turned forward
        k(0.18, [0, 0, -10], [-90, 0, 0], 'linear'),        // straight in
        k(0.25, [0, 0, -9], [-90, 0, 0]),
        k(0.42, REST, REST),
    ], [[0.18, 'hit']]),
    clip('quick_stab', 0.28, [
        k(0, REST, REST),
        k(0.06, [0.5, -0.5, 2], [-70, 0, -4], 'linear'),
        k(0.12, [0, 0.5, -7], [-88, 0, 0], 'linear'),
        k(0.16, [0, 0.5, -6.5], [-88, 0, 0]),
        k(0.28, REST, REST),
    ], [[0.12, 'hit']]),

    // ---- polearms and big blades ----
    clip('thrust', 0.7, [
        k(0, REST, REST),
        k(0.2, [-1, -1, 6], [-88, 0, 0]),                   // both hands back
        k(0.24, [-1, -1, 6.5], [-89, 0, 0], 'linear'),
        k(0.34, [0, 1, -13], [-92, 0, 0], 'linear'),        // long push
        k(0.46, [0, 1, -12], [-92, 0, 0]),
        k(0.7, REST, REST),
    ], [[0.34, 'hit']]),
    clip('lunge', 0.9, [
        k(0, REST, REST),
        k(0.22, [3, -3, 5], [-70, -15, -10]),               // crouch back
        k(0.3, [3, -3.5, 5.5], [-72, -15, -10], 'linear'),
        k(0.42, [0, 0, -16], [-90, 0, 0], 'linear'),        // the whole body goes in
        k(0.56, [0, -1, -15], [-92, 0, 0]),
        k(0.9, REST, REST),
    ], [[0.42, 'hit']]),
    clip('sweep', 0.9, [
        k(0, REST, REST),
        k(0.25, [8, -2, 4], [-60, -90, -30]),               // wound far right, low
        k(0.45, [0, -3, -6], [-80, 0, -20], 'linear'),      // wide flat arc: hit in front
        k(0.58, [-8, -3, -2], [-70, 90, -10]),
        k(0.9, REST, REST),
    ], [[0.45, 'hit']]),
    clip('spin_slash', 1.2, [
        k(0, REST, REST),
        k(0.2, [6, 0, 3], [-80, -60, 0]),
        k(0.38, [0, 0, -6], [-85, 0, 0]),                   // first pass in front
        k(0.55, [-6, 0, 0], [-85, 90, 0]),
        k(0.7, [0, 0, 6], [-85, 180, 0]),                   // behind (off screen)
        k(0.85, [6, 0, 0], [-85, 270, 0]),
        k(0.98, [0, 0, -6], [-85, 360, 0]),                 // second pass
        k(1.2, REST, [0, 360, 0]),                          // a full turn = rest
    ], [[0.38, 'hit'], [0.98, 'hit']]),

    // ---- heavy heads: chops and smashes ----
    clip('overhead_chop', 0.8, [
        k(0, REST, REST),
        k(0.22, [1, 4, 4], [40, 0, -8]),                    // up over the shoulder
        k(0.32, [1, 5, 5], [55, 0, -10]),                   // a beat at the top
        k(0.4, [0, 1, -6], [-60, 0, -4], 'linear'),         // arcs down
        k(0.45, [0, -3, -6], [-100, 0, 0], 'linear'),       // bites: hit
        k(0.55, [0, -5, -5], [-112, 0, 3]),
        k(0.8, REST, REST),
    ], [[0.45, 'hit']]),
    clip('smash', 1.0, [
        k(0, REST, REST),
        k(0.3, [0, 7, 5], [60, 0, 0]),                      // heaved up high
        k(0.45, [0, 8, 6], [72, 0, -3], 'linear'),          // held at the top
        k(0.56, [0, -6, -6], [-110, 0, 0], 'linear'),       // straight down with weight
        k(0.64, [0, -4.5, -5.5], [-98, 0, 0]),              // small bounce
        k(0.72, [0, -6, -6], [-108, 0, 0]),
        k(1.0, REST, REST),
    ], [[0.56, 'hit']]),

    // ---- fists ----
    clip('jab_right', 0.35, [
        k(0, REST, REST),
        k(0.06, [0.5, 0, 2], [5, 0, 0], 'linear'),
        k(0.13, [-2, 1, -10], [-10, 0, 0], 'linear'),
        k(0.18, [-2, 1, -9], [-10, 0, 0]),
        k(0.35, REST, REST),
    ], [[0.13, 'hit']]),
    clip('uppercut', 0.55, [
        k(0, REST, REST),
        k(0.14, [1, -5, 1], [20, 0, -5]),                   // dips low
        k(0.26, [-2, 6, -6], [-30, 0, 10], 'linear'),       // drives up
        k(0.32, [-2, 7, -5], [-35, 0, 12]),
        k(0.55, REST, REST),
    ], [[0.26, 'hit']]),

    // ---- ranged ----
    clip('bow_shoot', 0.9, [
        k(0, REST, REST),
        k(0.35, [0, 0, 3], [0, 0, -6]),                     // draw, bow canted
        k(0.55, [0, 0.2, 3.5], [0, 0, -6], 'linear'),       // aim, loose
        k(0.6, [0, 1, 5], [10, 0, -6]),                     // kick
        k(0.9, REST, REST),
    ], [[0.55, 'release']]),
    clip('crossbow_shoot', 0.75, [
        k(0, REST, REST),
        k(0.1, [0, -0.5, 0.5], [-2, 0, 0], 'linear'),       // braced
        k(0.15, [0, 1, 4], [12, 0, 0]),                     // recoil
        k(0.3, [0, 0.5, 2], [5, 0, 0]),
        k(0.5, [0, -4, 1], [30, 0, 8]),                     // tipped down to span it again
        k(0.75, REST, REST),
    ], [[0.12, 'release']]),
    clip('staff_cast', 0.8, [
        k(0, REST, REST),
        k(0.25, [0, 4, 2], [20, 0, 0]),                     // raised, gathering
        k(0.32, [0, 4.5, 2.5], [24, 0, 0], 'linear'),
        k(0.42, [0, 2, -6], [-50, 0, 0], 'linear'),         // thrust at the target: cast
        k(0.52, [0, 2, -6], [-50, 0, 0]),
        k(0.8, REST, REST),
    ], [[0.42, 'release']]),
    clip('throw', 0.65, [
        k(0, REST, REST),
        k(0.18, [2, 5, 6], [60, 0, -10]),                   // cocked behind the ear
        k(0.24, [2, 5.5, 6.5], [65, 0, -10], 'linear'),
        k(0.32, [-1, 1, -8], [-90, 0, 0], 'linear'),        // let go
        k(0.45, [0, -8, 0], [20, 0, 0], 'linear'),          // (hidden) a new one comes up from below
        k(0.65, REST, REST),
    ], [[0.32, 'release']], { scale: [[0, 1, 'step'], [0.33, 0, 'step'], [0.45, 1, 'linear']] }),
];
// jab_left: the right jab for the left hand.
CLIPS.push(mirror('jab_left', CLIPS.find((c) => c.name === 'jab_right')));

const spec = {
    name: 'weapon_attacks',
    bones: [{ name: 'grip', origin: [0, 0, 0] }],
    parts: [ // the stand-in: a plain short blade, grip at the origin
        b('brass', [-1, -4, -1], [1, -3, 1]), b('leather', [-1, -3, -1], [1, 2, 1]),
        b('iron', [-3, 2, -1], [3, 3, 1]),
        b('blade', [-1, 3, -0.5], [1, 13, 0.5]), b('blade', [-0.5, 13, -0.5], [0.5, 14, 0.5]),
    ],
    clips: CLIPS,
    obj: false,
    save: [`${ANIMS}/weapon_attacks.bbmodel`],
};
return await buildModel(spec);
