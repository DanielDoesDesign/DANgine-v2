// Checks the Blockbench files the game loads (rigs, weapon models, animation libraries).
// Usage: node tools/blockbench/scripts/validate.mjs [file.bbmodel ...]
//        (no files: every .bbmodel in game/sandbox/assets/models/bb and game/sandbox/assets/anims)
// Exit code 1 if anything fails. Import validateFile() / RULES to reuse it from another script.
//
// Every file: parses, cubes only with whole-unit sizes, textures embedded as PNG data, every face
// UV inside its texture, animators point at groups that exist (by uuid, matching name), keyframe
// times inside the clip, lengths between 0.1 and 10 s, loop is once / loop / hold.
// By kind (from the file name):
//   weapon_attacks*  library: bone `grip` at the origin; every clip but idle / equip ones has a
//                    timeline `hit` (melee) or `release` (ranged) event inside 0.2..1.3 s clips.
//   actor*           actor rig: root > body > head, arm_l, arm_r, leg_l, leg_r (see RULES.actor).
//   anything else    a weapon or prop: if it has groups, the outermost one is `grip` at the origin.
import { readFileSync, readdirSync, existsSync } from 'node:fs';
import { dirname, join, basename, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '../../..');

export const RULES = {
    // Clips in an attack library that carry no strike (no event required).
    attackNoEvent: /^(idle|equip|unequip|inspect|block)/,
    // Ranged clips use `release`; melee clips `hit`.
    attackRanged: /(shoot|cast|throw)/,
    actorBones: { root: null, body: 'root', head: 'body', arm_l: 'body', arm_r: 'body', leg_l: 'body', leg_r: 'body' },
    actorClips: ['idle', 'walk', 'run', 'talk', 'wave', 'point', 'nod', 'shake_head', 'kneel', 'sit', 'look_around'],
    actorLoops: ['idle', 'walk', 'run', 'talk'],
};

const kindOf = (file) => {
    const n = basename(file);
    if (n.startsWith('weapon_attacks')) return 'attacks';
    if (n.startsWith('actor')) return 'actor';
    return 'model';
};

// Groups by uuid with their parent (outliner tree), for bbmodel 4.x (groups nested in the outliner) and 5.x (`groups` list).
function groupTree(j) {
    const groups = new Map();
    for (const g of j.groups || []) groups.set(g.uuid, { name: g.name, origin: g.origin || [0, 0, 0], parent: null, children: [] });
    const walk = (nodes, parent) => {
        for (const n of nodes || []) {
            if (typeof n === 'string') { if (parent) groups.get(parent)?.children.push(n); continue; }
            if (!groups.has(n.uuid)) groups.set(n.uuid, { name: n.name, origin: n.origin || [0, 0, 0], parent: null, children: [] });
            groups.get(n.uuid).parent = parent;
            if (parent) groups.get(parent).children.push(n.uuid);
            walk(n.children, n.uuid);
        }
    };
    walk(j.outliner, null);
    return groups;
}

export function validateFile(file) {
    const errors = [], info = { clips: [] };
    const err = (m) => errors.push(m);
    let j;
    try { j = JSON.parse(readFileSync(file, 'utf8')); } catch (e) { return { file, errors: [`does not parse: ${e.message}`], info }; }
    const kind = kindOf(file);

    // Textures: embedded PNG.
    const tex = j.textures || [];
    if (!tex.length) err('no texture');
    for (const t of tex) if (!String(t.source || '').startsWith('data:image/png;base64,')) err(`texture ${t.name}: not embedded`);
    const tw = tex[0]?.uv_width || j.resolution?.width || 16, th = tex[0]?.uv_height || j.resolution?.height || 16;

    // Elements: cubes, whole sizes, UVs inside the atlas.
    for (const e of j.elements || []) {
        if (e.type && e.type !== 'cube') { err(`element ${e.name}: ${e.type}, cubes only`); continue; }
        const d = [0, 1, 2].map((k) => e.to[k] - e.from[k]);
        if (d.some((v) => v <= 0 || Math.abs(v - Math.round(v)) > 1e-6)) err(`cube ${e.name}: size ${d} not whole units`);
        for (const [f, face] of Object.entries(e.faces || {})) {
            if (face.texture === null || face.texture === undefined) continue;
            const [u0, v0, u1, v1] = face.uv;
            if (Math.min(u0, u1) < 0 || Math.max(u0, u1) > tw || Math.min(v0, v1) < 0 || Math.max(v0, v1) > th) err(`cube ${e.name} ${f}: uv ${face.uv} outside ${tw}x${th}`);
        }
    }
    if (!(j.elements || []).length) err('no cubes');

    // Bones.
    const groups = groupTree(j);
    const byName = new Map([...groups.values()].map((g) => [g.name, g]));
    const tops = [...groups.values()].filter((g) => !g.parent);
    if (kind === 'model' || kind === 'attacks') {
        if (kind === 'attacks' || groups.size) {
            if (tops.length !== 1 || tops[0].name !== 'grip') err(`outermost group must be one 'grip' (found ${tops.map((g) => g.name).join(', ') || 'none'})`);
            const grip = byName.get('grip');
            if (grip && grip.origin.some((v) => Math.abs(v) > 1e-6)) err(`grip pivot ${grip.origin}, want the origin`);
        }
        const loose = (j.outliner || []).filter((n) => typeof n === 'string');
        if (groups.size && loose.length) err(`${loose.length} cubes outside the grip group`);
    }
    if (kind === 'actor') {
        for (const [bone, parent] of Object.entries(RULES.actorBones)) {
            const g = byName.get(bone);
            if (!g) { err(`missing bone ${bone}`); continue; }
            const p = g.parent ? groups.get(g.parent).name : null;
            if (p !== parent) err(`bone ${bone}: parent ${p}, want ${parent}`);
        }
    }

    // Clips.
    const names = new Set();
    for (const a of j.animations || []) {
        const where = `clip ${a.name}`;
        if (names.has(a.name)) err(`${where}: duplicate name`);
        names.add(a.name);
        if (!(a.length >= 0.1 && a.length <= 10)) err(`${where}: length ${a.length}`);
        if (!['once', 'loop', 'hold'].includes(a.loop)) err(`${where}: loop '${a.loop}'`);
        const events = [];
        let keys = 0;
        for (const [id, an] of Object.entries(a.animators || {})) {
            if (an.type === 'effect' || id === 'effects') {
                for (const k of an.keyframes || []) {
                    if (k.channel === 'timeline') for (const dp of k.data_points || []) for (const line of String(dp.script || '').split('\n')) if (line.trim()) events.push({ t: k.time, name: line.trim().split(/\s+/)[0] });
                    if (k.channel === 'sound' || k.channel === 'particle') events.push({ t: k.time, name: k.channel });
                }
                continue;
            }
            const g = groups.get(id);
            if (!g) { err(`${where}: animator ${an.name} -> group ${id} does not exist`); continue; }
            if (an.name && an.name !== g.name) err(`${where}: animator name ${an.name} != group ${g.name}`);
            for (const k of an.keyframes || []) {
                ++keys;
                if (k.time < -1e-6 || k.time > a.length + 1e-6) err(`${where}: ${an.name} ${k.channel} key at ${k.time} outside 0..${a.length}`);
                for (const dp of k.data_points || []) for (const ax of ['x', 'y', 'z']) if (!Number.isFinite(Number(dp[ax]))) err(`${where}: ${an.name} ${k.channel} key at ${k.time}: ${ax} = '${dp[ax]}' is not a number`);
            }
        }
        for (const e of events) if (e.t < -1e-6 || e.t > a.length + 1e-6) err(`${where}: event ${e.name} at ${e.t} outside the clip`);
        if (!keys) err(`${where}: no keyframes`);
        if (kind === 'attacks' && !RULES.attackNoEvent.test(a.name)) {
            const want = RULES.attackRanged.test(a.name) ? 'release' : 'hit';
            const ev = events.filter((e) => e.name === want);
            if (!ev.length) err(`${where}: no '${want}' event`);
            if (a.length < 0.2 || a.length > 1.3) err(`${where}: attack length ${a.length} outside 0.2..1.3 s`);
            if (ev.some((e) => e.t < 0.05 || e.t > a.length - 0.05)) err(`${where}: '${want}' at the very start or end`);
        }
        info.clips.push({ name: a.name, length: a.length, loop: a.loop, events: events.map((e) => `${e.name}@${+e.t.toFixed(3)}`) });
    }
    if (kind === 'attacks' && !names.size) err('no clips');
    if (kind === 'actor') {
        for (const c of RULES.actorClips) if (!names.has(c)) err(`missing clip ${c}`);
        for (const c of RULES.actorLoops) { const a = (j.animations || []).find((x) => x.name === c); if (a && a.loop !== 'loop') err(`clip ${c} should loop`); }
    }
    info.kind = kind;
    info.bones = [...groups.values()].map((g) => g.name);
    return { file, errors, info };
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
    const verbose = process.argv.includes('-v');
    let files = process.argv.slice(2).filter((a) => a !== '-v');
    if (!files.length) {
        for (const d of ['game/sandbox/assets/models/bb', 'game/sandbox/assets/anims']) {
            const dir = join(ROOT, d);
            if (existsSync(dir)) files.push(...readdirSync(dir).filter((f) => f.endsWith('.bbmodel')).map((f) => join(dir, f)));
        }
    }
    let bad = 0;
    for (const f of files) {
        const r = validateFile(f);
        const n = basename(f);
        if (r.errors.length) { ++bad; console.log(`FAIL ${n}`); for (const e of r.errors) console.log(`  - ${e}`); }
        else console.log(`ok   ${n} (${r.info.kind}; bones ${r.info.bones.join(' ') || '-'}; ${r.info.clips.length} clips)`);
        if (verbose) for (const c of r.info.clips) console.log(`       ${c.name.padEnd(16)} ${String(c.length).padEnd(5)} ${c.loop.padEnd(5)} ${c.events.join(' ')}`);
    }
    console.log(`${files.length - bad}/${files.length} files ok`);
    process.exit(bad ? 1 : 0);
}
