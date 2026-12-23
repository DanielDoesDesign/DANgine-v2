// Minimal MCP client for the Blockbench plugin (streamable HTTP), for scripts and for sessions
// that have not loaded .mcp.json yet. Usage: node mcp.mjs list | node mcp.mjs call <tool> '<json args>'
const url = process.env.BB_MCP_URL || 'http://localhost:3000/bb-mcp';
let session;
async function rpc(method, params, id = Math.floor(Math.random() * 1e9)) {
    const headers = { 'Content-Type': 'application/json', Accept: 'application/json, text/event-stream' };
    if (session) headers['mcp-session-id'] = session;
    const res = await fetch(url, { method: 'POST', headers, body: JSON.stringify({ jsonrpc: '2.0', id, method, params }) });
    session = res.headers.get('mcp-session-id') || session;
    const text = await res.text();
    if (!text) return null;
    const data = text.startsWith('{') ? text : text.split('\n').filter((l) => l.startsWith('data:')).map((l) => l.slice(5)).pop();
    return JSON.parse(data);
}
await rpc('initialize', { protocolVersion: '2025-03-26', capabilities: {}, clientInfo: { name: 'dangine', version: '1' } });
await fetch(url, { method: 'POST', headers: { 'Content-Type': 'application/json', Accept: 'application/json, text/event-stream', 'mcp-session-id': session },
                   body: JSON.stringify({ jsonrpc: '2.0', method: 'notifications/initialized' }) });
const [cmd, name, args] = process.argv.slice(2);
if (cmd === 'list') {
    const r = await rpc('tools/list', {});
    for (const t of r.result.tools) console.log(`${t.name}: ${(t.description || '').split('\n')[0].slice(0, 110)}`);
} else if (cmd === 'schema') {
    const r = await rpc('tools/list', {});
    console.log(JSON.stringify(r.result.tools.find((t) => t.name === name)?.inputSchema, null, 1));
} else {
    const r = await rpc('tools/call', { name, arguments: args ? JSON.parse(args) : {} });
    console.log(JSON.stringify(r.result ?? r.error, null, 1).slice(0, 6000));
}
