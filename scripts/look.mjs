#!/usr/bin/env node
// look.mjs: frames of a cart through romdev for looking at (development): load, send requests, then step to each
// frame asked and capture it (one step a capture, never a call a frame), then shut the host down.
//   node scripts/look.mjs <cart.wasc> <out-prefix> <frame,frame,...> [--gl] [--cmd "<request>"]... [--input file.json]
// --wait N steps N frames before the requests (the shaders compile first). The input file is a romdev input timeline ([{frame, buttons:[...]}, ...]), applied from the load.
import { readFileSync, mkdirSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
const args = process.argv.slice(2);
const pos = [], cmds = [];
let gl = false, input = null, wait = 0, session = `rf-look-${process.pid}`;
for (let i = 0; i < args.length; i++) {
  if (args[i] === '--gl') gl = true;
  else if (args[i] === '--cmd') cmds.push(args[++i]);
  else if (args[i] === '--input') input = JSON.parse(readFileSync(args[++i], 'utf8'));
  else if (args[i] === '--session') session = args[++i];
  else if (args[i] === '--wait') wait = Number(args[++i]);
  else pos.push(args[i]);
}
const [cart, prefix, framesArg] = pos;
const frames = framesArg.split(',').map(Number).sort((a, b) => a - b);
const base = process.env.ROMDEV_URL || 'http://127.0.0.1:7331';
async function call(tool, a) {
  const r = await fetch(`${base}/tool/${tool}`, { method: 'POST', headers: { 'content-type': 'application/json', 'x-romdev-session': session }, body: JSON.stringify(a) });
  const t = await r.text();
  let b; try { b = JSON.parse(t); } catch { b = t; }
  if (!r.ok || (b && b.isError) || (b && b.error)) throw new Error(`${tool}: ${t.slice(0, 1500)}`);
  return b;
}
mkdirSync(dirname(resolve(prefix)), { recursive: true });
const keep = process.env.LOOK_KEEP === '1';
try {
  const r = await call('loadMedia', { platform: 'wasmcart', path: resolve(cart), ...(gl ? { wgpu: false } : {}) });
  console.log(`loaded on ${r.gpu}`);
  let at = 1;
  if (wait > 0) await call('frame', { op: 'step', frames: wait }), at += wait;
  if (input) { await call('input', { op: 'timeline', timeline: input }).catch(async (e) => { console.error(String(e).slice(0, 400)); }); }
  for (const text of cmds) {
    const rep = await call('wasm', { op: 'command', text });
    at++;
    console.log(text, '->', JSON.stringify(rep.reply ?? rep).slice(0, 200));
  }
  for (const f of frames) {
    if (f > at) await call('frame', { op: 'step', frames: f - at }), at = f;
    const out = `${resolve(prefix)}-${String(f).padStart(5, '0')}.png`;
    await call('frame', { op: 'screenshot', path: out });
    console.log(out);
  }
  if (process.env.LOOK_FIELDS) {
    const st = await call('wasm', { op: 'debugState' });
    const want = process.env.LOOK_FIELDS.split(',');
    for (const f of st.fields || []) if (want.includes(f.name)) console.log(f.name, JSON.stringify(f.value ?? f.values));
  }
} finally {
  if (!keep) await call('host', { op: 'shutdown' }).catch(() => {});
}
