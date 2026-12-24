// Runs JavaScript inside the project's Blockbench (started with launch.ps1 -Debug) and prints the
// result as JSON. Usage: node bb.mjs "<expression>"   |   node bb.mjs -f script.js
// The code runs in Blockbench's window with its full API (Cube, Texture, Project, Codecs, ...);
// edits show up live. Async code: the value of the last expression may be a promise.
// Scripts (-f): a line `// @include other.js` is replaced by that file (path relative to the
// script), and `BB_ROOT` is defined as the checkout this bb.mjs lives in (outputs go there, so a
// worktree builds into itself).
import { readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const port = process.env.BB_DEBUG_PORT || 9229;
const args = process.argv.slice(2);
const root = resolve(dirname(fileURLToPath(import.meta.url)), '../..').replaceAll('\\', '/');
const expand = (file) => readFileSync(file, 'utf8').replace(/^\/\/ @include (\S+)[ \t]*$/gm, (_, f) => expand(resolve(dirname(file), f)));
const code = args[0] === '-f' ? `const BB_ROOT = ${JSON.stringify(root)};\n${expand(resolve(args[1]))}` : args.join(' ');
const targets = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
const page = targets.find((t) => t.type === 'page');
if (!page) throw new Error('no Blockbench page: start it with tools/blockbench/launch.ps1 -Debug');

const ws = new WebSocket(page.webSocketDebuggerUrl);
await new Promise((ok, fail) => { ws.onopen = ok; ws.onerror = fail; });
let id = 0;
const pending = new Map();
ws.onmessage = (m) => {
    const msg = JSON.parse(m.data);
    if (msg.id && pending.has(msg.id)) { pending.get(msg.id)(msg); pending.delete(msg.id); }
};
const send = (method, params) => new Promise((ok) => { pending.set(++id, ok); ws.send(JSON.stringify({ id, method, params })); });

const wrapped = `(async () => { ${code.includes('return') ? code : 'return (' + code + ')'} })()`;
const res = await send('Runtime.evaluate', { expression: wrapped, awaitPromise: true, returnByValue: true, userGesture: true });
ws.close();
if (res.result?.exceptionDetails) {
    console.error('ERROR', res.result.exceptionDetails.exception?.description || res.result.exceptionDetails.text);
    process.exit(1);
}
console.log(JSON.stringify(res.result?.result?.value ?? null, null, 2));
