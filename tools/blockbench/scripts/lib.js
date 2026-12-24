// Shared by the build scripts (a `// @include lib.js` line; bb.mjs pastes it in and defines BB_ROOT):
// the palette, the material painters, buildModel (cubes, atlas, bones, clips, save + OBJ export).
const ROOT = typeof BB_ROOT === 'string' ? BB_ROOT : 'C:/softdev/DANgine';
const OUT = `${ROOT}/game/sandbox/assets/models/bb`;   // obj/mtl/png (+ runtime .bbmodel)
const SRC = `${ROOT}/tools/blockbench/models`;         // editable .bbmodel
const ANIMS = `${ROOT}/game/sandbox/assets/anims`;      // animation libraries
const ONLY = globalThis.BB_ONLY || null;
const PAD = 1; // texels of edge copy around each patch (mipmaps)

// ---- palette: every colour in the set comes from here --------------------------------------
const PAL = {
    wood: [[74, 48, 30], [112, 74, 44], [146, 100, 60], [176, 128, 80]],
    darkwood: [[46, 30, 20], [70, 46, 30], [94, 64, 40], [118, 84, 54]],
    bark: [[44, 32, 24], [66, 48, 34], [90, 66, 46], [110, 84, 58]],
    deadwood: [[62, 56, 52], [88, 80, 72], [114, 104, 92], [140, 130, 116]],
    rings: [[96, 62, 36], [150, 108, 66], [184, 142, 92], [206, 168, 116]],
    leaves: [[30, 56, 32], [44, 80, 40], [64, 108, 50], [100, 140, 62]],
    stone: [[70, 70, 76], [104, 102, 104], [130, 126, 124], [158, 152, 144]],
    rock: [[66, 62, 60], [94, 90, 86], [120, 114, 106], [146, 138, 126]],
    moss: [[44, 66, 36], [62, 88, 46], [84, 110, 56], [110, 132, 66]],
    metal: [[38, 40, 46], [62, 64, 72], [92, 96, 104], [140, 144, 152]],
    steel: [[84, 90, 102], [130, 136, 148], [176, 182, 192], [226, 230, 238]],
    brass: [[110, 74, 26], [160, 116, 44], [210, 166, 76], [240, 212, 130]],
    leather: [[60, 38, 26], [94, 60, 38], [122, 82, 50], [146, 104, 66]],
    red: [[86, 24, 30], [130, 36, 40], [168, 58, 52], [200, 96, 76]],
    blue: [[30, 40, 80], [46, 62, 118], [72, 92, 152], [110, 130, 182]],
    green: [[30, 62, 40], [44, 88, 54], [66, 116, 70], [100, 146, 90]],
    ochre: [[110, 80, 28], [156, 116, 40], [196, 152, 60], [224, 188, 100]],
    hay: [[132, 100, 46], [170, 136, 66], [204, 170, 92], [228, 202, 128]],
    rope: [[100, 78, 48], [134, 108, 70], [164, 136, 92], [190, 164, 116]],
    glass: [[36, 56, 66], [62, 92, 104], [100, 140, 150], [190, 220, 220]],
    potion: [[100, 18, 36], [156, 30, 50], [210, 64, 80], [250, 170, 170]],
    void: [[6, 5, 8], [12, 10, 14], [20, 17, 22], [30, 26, 32]],
    screen: [[10, 36, 34], [20, 70, 62], [60, 170, 140], [170, 250, 220]],
    gem: [[18, 76, 108], [34, 132, 166], [90, 200, 220], [220, 252, 255]],
    flame: [[190, 60, 20], [232, 120, 34], [252, 186, 70], [255, 236, 150]],
    lamp: [[170, 110, 40], [220, 160, 60], [250, 210, 110], [255, 244, 190]],
    bone: [[150, 140, 116], [184, 174, 148], [212, 204, 178], [236, 230, 210]],
    cap: [[110, 22, 24], [158, 36, 32], [194, 56, 44], [222, 96, 74]],
    dirt: [[56, 40, 28], [78, 58, 40], [100, 76, 54], [120, 94, 68]],
    turf: [[40, 64, 32], [56, 86, 40], [76, 108, 50], [102, 128, 60]],
    reed: [[58, 82, 40], [82, 108, 50], [112, 134, 62], [146, 158, 84]],
    cattail: [[60, 38, 24], [84, 54, 32], [106, 70, 42], [128, 90, 56]],
    brew: [[40, 90, 34], [70, 140, 50], [120, 190, 70], [190, 236, 130]],
    water: [[30, 50, 70], [44, 72, 96], [70, 104, 128], [150, 190, 210]],
    ash: [[40, 38, 36], [60, 56, 52], [84, 78, 72], [120, 70, 40]],
    feather: [[150, 146, 136], [190, 186, 176], [222, 218, 208], [244, 242, 236]],
};

// ---- painters: (w, h, face, rnd, opt) -> rows of palette picks [palette, shade 0..3] or rgb ----
// shade() is the one rule for every face: a lighter top row and a darker bottom row on the sides,
// a soft dark rim on tops, for patches big enough to carry it.
const clamp = (v) => Math.max(0, Math.min(255, Math.round(v)));
const pick = (p, i) => PAL[p][Math.max(0, Math.min(3, i))];
const noisy = (rnd, base, spread = 1) => base + (rnd() < 0.18 * spread ? -1 : rnd() < 0.18 * spread ? 1 : 0);
const side = (f) => f !== 'up' && f !== 'down';

const PAINT = {
    // Boards: seams every 4 texels across the grain, streaks along it, a knot now and then.
    planks(w, h, f, rnd, o, pal = o.pal || 'wood') {
        const along = o.grain === 'v' ? 'v' : o.grain === 'h' ? 'h' : side(f) ? (h > w ? 'v' : 'h') : w >= h ? 'h' : 'v';
        const out = [];
        const off = Math.floor(rnd() * 4);
        for (let y = 0; y < h; y++) {
            const row = [];
            for (let x = 0; x < w; x++) {
                const a = along === 'h' ? x : y, b = along === 'h' ? y : x; // a: along the grain
                const board = Math.floor((b + off) / 4);
                const seam = (b + off) % 4 === 3;
                let s = seam ? 0 : 1 + ((board * 7 + Math.floor(a / 5)) % 3 === 0 ? 1 : 0);
                if (!seam && rnd() < 0.12) s = Math.max(1, s - 1);
                if (!seam && ((a + board * 3) % 9 === 0) && rnd() < 0.5) s = 2;
                row.push([pal, s]);
            }
            out.push(row);
        }
        if (w * h > 60 && rnd() < 0.7) { const kx = 1 + Math.floor(rnd() * (w - 2)), ky = 1 + Math.floor(rnd() * (h - 2)); out[ky][kx] = [pal, 0]; }
        return out;
    },
    darkplanks(w, h, f, rnd, o) { return PAINT.planks(w, h, f, rnd, o, 'darkwood'); },
    // Bark: vertical runs on the sides; end grain (rings) on tops.
    bark(w, h, f, rnd, o, pal = o.pal || 'bark') {
        if (!side(f) && !o.grain) return PAINT.rings(w, h, f, rnd, o);
        const vertical = o.grain !== 'h';
        const cols = [];
        const n = vertical ? w : h, len = vertical ? h : w;
        for (let i = 0; i < n; i++) {
            const col = [];
            let s = 1 + Math.floor(rnd() * 2);
            for (let j = 0; j < len; j++) { if (rnd() < 0.2) s = 1 + Math.floor(rnd() * 3) - (rnd() < 0.15 ? 1 : 0); col.push([pal, Math.max(0, Math.min(2, s))]); }
            cols.push(col);
        }
        return grid(w, h, (x, y) => (vertical ? cols[x][y] : cols[y][x]));
    },
    deadwood(w, h, f, rnd, o) { return PAINT.bark(w, h, f, rnd, o, 'deadwood'); },
    rings(w, h, f, rnd) {
        const cx = (w - 1) / 2, cy = (h - 1) / 2;
        return grid(w, h, (x, y) => {
            const edge = x === 0 || y === 0 || x === w - 1 || y === h - 1;
            if (edge && w > 2 && h > 2) return ['bark', 1];
            const r = Math.round(Math.max(Math.abs(x - cx), Math.abs(y - cy)) * 1.3);
            return ['rings', r % 2 ? 1 : 2 + (r === 0 ? 1 : 0)];
        });
    },
    // Leaves: clumps of three greens, lighter on top, darker underneath.
    leaves(w, h, f, rnd) {
        const lift = f === 'up' ? 1 : f === 'down' ? -1 : 0;
        return grid(w, h, (x, y) => {
            const r = rnd();
            let s = r < 0.22 ? 0 : r < 0.62 ? 1 : r < 0.9 ? 2 : 3;
            if (side(f) && y < 2 && s < 3 && rnd() < 0.4) s++;
            return ['leaves', Math.max(0, Math.min(3, s + lift))];
        });
    },
    // Dressed stone: courses 4 high, blocks 6..8 long, mortar lines, each block its own tone.
    stone(w, h, f, rnd, o) {
        const course = 4, tones = [];
        for (let i = 0; i < 64; i++) tones.push(1 + Math.floor(rnd() * 3) - (rnd() < 0.15 ? 1 : 0));
        return grid(w, h, (x, y) => {
            const row = Math.floor(y / course);
            const shift = row % 2 ? 4 : 0;
            const bx = Math.floor((x + shift) / 7);
            if (y % course === course - 1 || (x + shift) % 7 === 6) return ['stone', 0];
            const t = tones[(row * 5 + bx) % 64];
            return ['stone', Math.max(1, Math.min(3, noisy(rnd, t, 0.5)))];
        });
    },
    // Smooth cut stone (headstones, plinths): soft mottling only.
    ashlar(w, h, f, rnd) { return grid(w, h, () => ['stone', Math.max(1, Math.min(3, noisy(rnd, 2, 1.2)))]); },
    // Field rock: blotches 3 texels wide plus a crack or two.
    rock(w, h, f, rnd) {
        const bw = Math.ceil(w / 3) + 1, bh = Math.ceil(h / 3) + 1, blot = [];
        for (let i = 0; i < bw * bh; i++) blot.push(1 + Math.floor(rnd() * 3));
        const out = grid(w, h, (x, y) => ['rock', noisy(rnd, blot[Math.floor(y / 3) * bw + Math.floor(x / 3)], 0.8)]);
        for (let c = 0; c < Math.floor(w * h / 70); c++) {
            let x = Math.floor(rnd() * w), y = Math.floor(rnd() * h);
            for (let k = 0; k < 5 && x >= 0 && x < w && y >= 0 && y < h; k++) { out[y][x] = ['rock', 0]; x += rnd() < 0.5 ? 1 : 0; y += 1; }
        }
        return out;
    },
    moss(w, h, f, rnd) { return grid(w, h, () => ['moss', noisy(rnd, rnd() < 0.5 ? 1 : 2, 1.2)]); },
    // Metal: plain plate, a bright top edge, rivets in the corners of big plates.
    metal(w, h, f, rnd, o, pal = o.pal || 'metal') {
        const out = grid(w, h, (x, y) => [pal, noisy(rnd, 1, 0.5)]);
        if (side(f) && h >= 3) for (let x = 0; x < w; x++) out[0][x] = [pal, 2];
        if (w >= 6 && h >= 5) for (const [x, y] of [[1, 1], [w - 2, 1], [1, h - 2], [w - 2, h - 2]]) out[y][x] = [pal, 3];
        return out;
    },
    iron(w, h, f, rnd, o) { return PAINT.metal(w, h, f, rnd, { ...o, pal: 'metal' }); },
    brass(w, h, f, rnd, o) { return PAINT.metal(w, h, f, rnd, { ...o, pal: 'brass' }); },
    // Blades: bright steel with lit edges and a darker fuller down the middle of wide faces.
    blade(w, h, f, rnd) {
        const long = h >= w; // the edge runs along the longer side
        return grid(w, h, (x, y) => {
            const a = long ? x : y, n = long ? w : h;
            if (n >= 2 && (a === 0 || a === n - 1)) return ['steel', 3];
            if (n >= 3 && a === Math.floor(n / 2)) return ['steel', 1];
            return ['steel', rnd() < 0.1 ? 1 : 2];
        });
    },
    // A dark opening: near-black, a touch lighter at the top where light falls in.
    void(w, h, f, rnd) { return grid(w, h, (x, y) => ['void', y < 2 ? 2 : y < h * 0.3 ? 1 : 0]); },
    // A rune screen: dark glass with rows of glowing glyphs and a bright rim.
    screen(w, h, f, rnd) {
        if (f !== 'south') return grid(w, h, () => ['screen', 0]);
        return grid(w, h, (x, y) => {
            if (x === 0 || y === 0 || x === w - 1 || y === h - 1) return ['screen', 2];
            if (y % 2 === 0 && rnd() < 0.55) return ['screen', rnd() < 0.3 ? 3 : 2];
            return ['screen', rnd() < 0.15 ? 1 : 0];
        });
    },
    leather(w, h, f, rnd) {
        const out = grid(w, h, () => ['leather', noisy(rnd, 1, 1)]);
        if (w >= 4 && h >= 6) for (let y = 1; y < h - 1; y += 2) { out[y][0] = ['leather', 3]; out[y][w - 1] = ['leather', 3]; } // stitching
        return out;
    },
    // Woven cloth: a faint two-tone weave.
    cloth(w, h, f, rnd, o) { const p = o.pal || 'red'; return grid(w, h, (x, y) => [p, ((x + y) % 2 ? 1 : 2) - (rnd() < 0.08 ? 1 : 0)]); },
    // A banner face: weave, a gold border and a diamond.
    banner(w, h, f, rnd, o) {
        if (f !== 'south' && f !== 'north') return PAINT.cloth(w, h, f, rnd, o);
        const out = PAINT.cloth(w, h, f, rnd, o), cx = (w - 1) / 2, cy = h * 0.45;
        return out.map((row, y) => row.map((c, x) => {
            if (x === 1 || x === w - 2 || y === 1) return ['brass', 2];
            if (Math.abs(x - cx) + Math.abs(y - cy) * 0.8 <= 3.2) return ['brass', Math.abs(x - cx) + Math.abs(y - cy) < 1.5 ? 3 : 2];
            return c;
        }));
    },
    // Book spines: a colour, two bands, a title dash.
    book(w, h, f, rnd, o) {
        const p = o.pal || 'red';
        if (f !== 'south') return grid(w, h, (x, y) => (f === 'up' || f === 'down' ? ['bone', 2 - (x % 2)] : [p, 1]));
        return grid(w, h, (x, y) => (y === 1 || y === h - 2 ? ['brass', 2] : [p, y === 0 ? 2 : 1 + (x === 0 ? 1 : 0)]));
    },
    // Straw: streaks along the bale.
    hay(w, h, f, rnd) {
        const horiz = f === 'east' || f === 'west' ? false : true;
        const streak = [];
        for (let i = 0; i < 64; i++) streak.push(1 + Math.floor(rnd() * 3));
        return grid(w, h, (x, y) => ['hay', (rnd() < 0.15 ? -1 : 0) + streak[(horiz ? y : x) % 64] + (rnd() < 0.1 ? 1 : 0)]);
    },
    rope(w, h, f, rnd) { return grid(w, h, (x, y) => ['rope', (x + y) % 3 === 0 ? 0 : 2]); },
    // See-through things: a body colour, a bright glint top-left, darker low down.
    glassy(w, h, f, rnd, o) {
        const p = o.pal || 'glass';
        return grid(w, h, (x, y) => {
            if (x === 0 && y === 0 && w > 1 && h > 1) return [p, 3];
            if (x === 1 && y === 1 && w > 3 && h > 3) return [p, 3];
            return [p, y >= h - 1 && h > 2 ? 0 : y > h / 2 ? 1 : 2];
        });
    },
    glass(w, h, f, rnd, o) { return PAINT.glassy(w, h, f, rnd, { pal: 'glass' }); },
    potion(w, h, f, rnd, o) { return PAINT.glassy(w, h, f, rnd, { pal: 'potion' }); },
    gem(w, h, f, rnd) { return grid(w, h, (x, y) => ['gem', x + y === 0 ? 3 : (x + y) % 3 === 0 ? 2 : x > y ? 1 : 2]); },
    lamp(w, h, f, rnd) { return grid(w, h, (x, y) => ['lamp', y === 0 ? 1 : x === 0 || x === w - 1 ? 2 : 3]); },
    brew(w, h, f, rnd) { return grid(w, h, () => ['brew', rnd() < 0.15 ? 3 : rnd() < 0.5 ? 2 : 1]); },
    water(w, h, f, rnd) { return grid(w, h, (x, y) => ['water', (x + 2 * y) % 5 === 0 ? 3 : rnd() < 0.4 ? 2 : 1]); },
    // Fire: red at the root, yellow at the tips, a flicker of brighter texels.
    flame(w, h, f, rnd) { return grid(w, h, (x, y) => ['flame', Math.min(3, Math.floor((h - y) / Math.max(1, h) * 3.2) + (rnd() < 0.15 ? 1 : 0))]); },
    ash(w, h, f, rnd) { return grid(w, h, () => ['ash', rnd() < 0.08 ? 3 : noisy(rnd, 1, 1.5)]); },
    bone(w, h, f, rnd) { return grid(w, h, () => ['bone', noisy(rnd, 2, 0.8)]); },
    // Toadstool cap: red with pale spots; gills underneath.
    cap(w, h, f, rnd) {
        if (f === 'down') return grid(w, h, (x, y) => ['bone', (x + y) % 2 ? 0 : 1]);
        return grid(w, h, (x, y) => (((x * 7 + y * 13) % 11 === 0 && x % 2 === 0) || rnd() < 0.03 ? ['bone', 3] : ['cap', noisy(rnd, 1, 1)]));
    },
    dirt(w, h, f, rnd) { return grid(w, h, () => ['dirt', noisy(rnd, 1, 1.4)]); },
    // Turf: grass on top, a fringe of grass over dirt on the sides.
    turf(w, h, f, rnd) {
        if (f === 'up') return grid(w, h, () => ['turf', noisy(rnd, 2, 1.2)]);
        return grid(w, h, (x, y) => (y === 0 || (y === 1 && rnd() < 0.4) ? ['turf', 1] : ['dirt', noisy(rnd, 1, 1)]));
    },
    reed(w, h, f, rnd) { return grid(w, h, (x, y) => ['reed', y < h * 0.3 ? 3 : y < h * 0.7 ? 2 : 1]); },
    cattail(w, h, f, rnd) { return grid(w, h, () => ['cattail', noisy(rnd, 1, 1)]); },
    feather(w, h, f, rnd) { return grid(w, h, (x, y) => ['feather', y === 0 ? 3 : 2 - (x % 2)]); },
    berry(w, h) { return grid(w, h, () => ['red', 3]); },
    // Signboard: planks with a line of dark "letters".
    sign(w, h, f, rnd, o) {
        const out = PAINT.planks(w, h, f, rnd, { grain: 'h' });
        if (f === 'south' && h >= 3) for (let x = 2; x < w - 2; x++) if (rnd() < 0.7) out[Math.floor(h / 2)][x] = ['darkwood', 0];
        return out;
    },
    // Headstone front: smooth stone with a carved cross.
    headstone(w, h, f, rnd) {
        const out = PAINT.ashlar(w, h, f, rnd);
        if (f !== 'south') return out;
        const cx = Math.floor(w / 2);
        for (let y = 2; y < Math.min(h - 2, 10); y++) out[y][cx] = ['stone', 0];
        for (let x = cx - 2; x <= cx + 2; x++) if (out[4]) out[4][x] = ['stone', 0];
        return out;
    },
};
function grid(w, h, fn) { const out = []; for (let y = 0; y < h; y++) { const r = []; for (let x = 0; x < w; x++) r.push(fn(x, y)); out.push(r); } return out; }

function shadeEdges(px, w, h, f) {
    if (w < 4 || h < 4) return px;
    return px.map((row, y) => row.map((c, x) => {
        let k = 1;
        if (side(f)) { if (y === 0) k = 1.1; else if (y === h - 1) k = 0.8; else if (x === 0 || x === w - 1) k = 0.92; }
        else if (x === 0 || y === 0 || x === w - 1 || y === h - 1) k = 0.88;
        return [clamp(c[0] * k), clamp(c[1] * k), clamp(c[2] * k)];
    }));
}

// ---- model building --------------------------------------------------------------------------
const FACES = ['north', 'south', 'east', 'west', 'up', 'down'];
function faceSize(d, f) { return f === 'north' || f === 'south' ? [d[0], d[1]] : f === 'east' || f === 'west' ? [d[2], d[1]] : [d[0], d[2]]; }
function hashStr(s) { let h = 2166136261; for (const ch of s) h = Math.imul(h ^ ch.charCodeAt(0), 16777619); return h >>> 0; }
function rng(seed) { let s = seed % 2147483647 || 1; return () => ((s = (s * 16807) % 2147483647) / 2147483647); }

// b(material, from, to, opts): one cube. opts: rot [x,y,z] degrees about origin (default: cube centre),
// faces {face: material} overrides, grain 'h'|'v', pal (palette for cloth/metal/books), open [faces to skip].
const b = (mat, from, to, o = {}) => ({ mat, from, to, ...o });

async function buildModel(spec) {
    newProject(Formats.free);
    Project.name = spec.name;
    // 1. Patches: one per visible face, exactly the face's size.
    const patches = [];
    spec.parts.forEach((p, i) => {
        const d = [0, 1, 2].map((k) => p.to[k] - p.from[k]);
        d.forEach((v) => { if (Math.abs(v - Math.round(v)) > 1e-6 || v <= 0) throw new Error(`${spec.name} part ${i}: size ${d}`); });
        p.dims = d.map(Math.round);
        p.faceList = FACES.filter((f) => !(p.open || []).includes(f) && !(f === 'down' && p.from[1] === 0 && !p.rot));
        for (const f of p.faceList) {
            const [w, h] = faceSize(p.dims, f);
            patches.push({ part: i, face: f, w, h, pw: w + 2 * PAD, ph: h + 2 * PAD });
        }
    });
    // 2. Shelf-pack into the narrowest power-of-two atlas that stays at most twice as tall as wide.
    const order = [...patches].sort((a, z) => z.ph - a.ph || z.pw - a.pw);
    let W = 16, H;
    for (;; W *= 2) {
        let x = 0, y = 0, shelf = 0, ok = true;
        for (const q of order) {
            if (q.pw > W) { ok = false; break; }
            if (x + q.pw > W) { x = 0; y += shelf; shelf = 0; }
            q.x = x; q.y = y; x += q.pw; shelf = Math.max(shelf, q.ph);
        }
        if (!ok) continue;
        H = 16; while (H < y + shelf) H *= 2;
        if (H <= W * 2) break;
    }
    // 3. Paint every patch (plus its padding) into the atlas.
    const canvas = document.createElement('canvas');
    canvas.width = W; canvas.height = H;
    const g = canvas.getContext('2d');
    const img = g.createImageData(W, H);
    for (const q of patches) {
        const p = spec.parts[q.part];
        const mat = (p.faces && p.faces[q.face]) || p.mat;
        const painter = PAINT[mat];
        if (!painter) throw new Error(`${spec.name}: no painter '${mat}'`);
        const rnd = rng(hashStr(`${spec.name}/${q.part}/${q.face}`));
        let px = painter(q.w, q.h, q.face, rnd, p).map((row) => row.map((c) => (typeof c[0] === 'string' ? pick(c[0], c[1]) : c)));
        px = shadeEdges(px, q.w, q.h, q.face);
        for (let y = -PAD; y < q.h + PAD; y++) for (let x = -PAD; x < q.w + PAD; x++) {
            const c = px[Math.max(0, Math.min(q.h - 1, y))][Math.max(0, Math.min(q.w - 1, x))];
            const o = ((q.y + PAD + y) * W + (q.x + PAD + x)) * 4;
            img.data[o] = c[0]; img.data[o + 1] = c[1]; img.data[o + 2] = c[2]; img.data[o + 3] = 255;
        }
    }
    g.putImageData(img, 0, 0);
    Project.texture_width = W; Project.texture_height = H;
    const atlas = canvas.toDataURL('image/png');
    const tex = new Texture({ name: `${spec.name}.png` }).fromDataURL(atlas).add(false);
    if ('uv_width' in tex) { tex.uv_width = W; tex.uv_height = H; }
    // 4. Bones (groups), outermost first: spec.bones [{name, origin, parent}]. Parts go into
    //    part.bone, or the first bone. No bones: cubes stay loose (props).
    const bones = {};
    for (const bn of spec.bones || []) {
        bones[bn.name] = new Group({ name: bn.name, origin: bn.origin || [0, 0, 0], rotation: bn.rotation || [0, 0, 0] }).init();
        if (bn.parent) bones[bn.name].addTo(bones[bn.parent]);
    }
    const firstBone = spec.bones?.length ? spec.bones[0].name : null;
    // 5. Cubes, each face mapped 1:1 onto its patch.
    spec.parts.forEach((p, i) => {
        const centre = [0, 1, 2].map((k) => (p.from[k] + p.to[k]) / 2);
        const cube = new Cube({ name: p.name || p.mat, from: p.from, to: p.to, origin: p.origin || centre, rotation: p.rot || [0, 0, 0] }).init();
        cube.applyTexture(tex, true);
        for (const f of FACES) {
            const q = patches.find((z) => z.part === i && z.face === f);
            if (!q) { cube.faces[f].texture = null; continue; }
            cube.faces[f].uv = [q.x + PAD, q.y + PAD, q.x + PAD + q.w, q.y + PAD + q.h];
        }
        const bone = p.bone || firstBone;
        if (bone) {
            if (!bones[bone]) throw new Error(`${spec.name} part ${i}: no bone '${bone}'`);
            cube.addTo(bones[bone]);
        }
    });
    // 6. Clips (spec.clips, see addClip).
    for (const clip of spec.clips || []) addClip(clip, bones);
    Canvas.updateAll();
    // .bbmodel: the editable copy in tools/blockbench/models, plus spec.save (runtime copies the game loads).
    const bb = Codecs.project.compile();
    Codecs.project.write(bb, `${SRC}/${spec.name}.bbmodel`);
    for (const path of spec.save || []) Codecs.project.write(bb, path);
    // obj + mtl + png side by side (the exporter splits the path on '\', so give it a Windows path).
    if (spec.obj !== false) Codecs.obj.write(null, `${OUT}/${spec.name}.obj`.replaceAll('/', '\\'));
    const result = { name: spec.name, cubes: spec.parts.length, atlas: `${W}x${H}`, clips: (spec.clips || []).length };
    Project.saved = true;
    await Project.close(true);
    return result;
}

// A clip: { name, length (s), loop: 'once' | 'loop' | 'hold', bones: { <bone>: { pos, rot, scale } },
// events: [[time, 'hit'], ...] }. Each track is a list of keys [time, [x, y, z], interpolation?]
// (interpolation: 'linear' (default), 'catmullrom', 'step', 'bezier'); or { ease, keys } to give
// all its keys one interpolation. Positions in units (16 per metre), rotations in degrees
// (Blockbench's Euler order), scale as a factor. Events become timeline keyframes (one per time;
// the script is the event name plus data, e.g. 'hit' or 'sound swing').
function addClip(clip, bones) {
    const anim = new Animation({ name: clip.name, length: clip.length, loop: clip.loop || 'once', snapping: clip.snapping || 100 }).add();
    for (const [boneName, tracks] of Object.entries(clip.bones || {})) {
        const bone = bones[boneName];
        if (!bone) throw new Error(`clip ${clip.name}: no bone '${boneName}'`);
        const animator = anim.getBoneAnimator(bone);
        for (const [key, channel] of [['pos', 'position'], ['rot', 'rotation'], ['scale', 'scale']]) {
            let track = tracks[key];
            if (!track) continue;
            const ease = Array.isArray(track) ? null : track.ease;
            if (!Array.isArray(track)) track = track.keys;
            for (const [time, v, interp] of track) {
                if (time < 0 || time > clip.length + 1e-6) throw new Error(`clip ${clip.name}: ${boneName} ${channel} key at ${time}`);
                const vv = typeof v === 'number' ? [v, v, v] : v;
                animator.addKeyframe({ channel, time, data_points: [{ x: vv[0], y: vv[1], z: vv[2] }], interpolation: interp || ease || 'linear' });
            }
        }
    }
    if (clip.events?.length) {
        const fx = anim.animators.effects || (anim.animators.effects = new EffectAnimator(anim));
        const byTime = new Map();
        for (const [t, script] of clip.events) byTime.set(t, [...(byTime.get(t) || []), script]);
        for (const [t, lines] of byTime) fx.addKeyframe({ channel: 'timeline', time: t, data_points: [{ script: lines.join('\n') }] });
    }
    return anim;
}
