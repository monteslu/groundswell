#!/usr/bin/env node
// burst: a moment of play as a frame burst (development): the cart on romdev, into play, debug commands to set the
// scene, then the pad held while shots are taken every few frames, and a GIF of them.
//   node scripts/burst.mjs <name> --frames 120 --every 6 [--pad south,right] [--cmd "goto 40 60"]... [--then-pad ...]
//       [--pre n] [--gpu gl|webgpu] [--app groundswell] [--env K=V]
// --first "<command>": a command before the --pre frames. --pre n: frames of play before the commands; --settle n: frames after them, before the burst; --then "<command>": one as it starts.
import { mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { openCart, call, ROOT } from '../tests/lib/romdev.mjs';

const a = process.argv.slice(2);
const name = a[0];
const opt = (k, d) => { const i = a.indexOf(k); return i >= 0 ? a[i + 1] : d; };
const all = (k) => a.flatMap((x, i) => (x === k ? [a[i + 1]] : []));
const FRAMES = +opt('--frames', 120), EVERY = +opt('--every', 6), PRE = +opt('--pre', 60), SETTLE = +opt('--settle', 30);
const pads = all('--pad').length ? all('--pad') : [''];
const dir = join(ROOT, 'out/burst', name);
rmSync(dir, { recursive: true, force: true }), mkdirSync(dir, { recursive: true });
const h = await openCart(opt('--app', 'groundswell'), { gpu: opt('--gpu', 'webgpu'), seed: 1, tag: `gs-burst-${name}` });
try {
  for (const e of all('--env')) await h.command(`env ${e}`);
  await h.step(200);
  if (opt('--app', 'groundswell') !== 'groundswell_auto') await h.timeline([{ frame: h.frame + 2, buttons: ['south'], until: h.frame + 8 }, ...(a.includes('--panel') ? [] : [{ frame: h.frame + 40, buttons: ['west'], until: h.frame + 44 }, { frame: h.frame + 100, buttons: ['south'], until: h.frame + 104 }])], h.frame + 140) /* the title, then the campaign's map, a single match, and its panel (--panel: stay on the map) */;
  for (const c of all('--first')) console.log(c, JSON.stringify(await h.command(c)));
  await h.step(PRE);
  for (const c of all('--cmd')) console.log(c, JSON.stringify(await h.command(c)));
  await h.step(SETTLE);
  for (const c of all('--then')) console.log(c, JSON.stringify(await h.command(c)));
  let k = 0;
  /* --pad "east,right" (an even share of --frames), or "east@20" (that many frames), or a repeat "4*east@20;right@6" */
  const steps = pads.flatMap((p) => {
    const m = /^(\d+)\*(.*)$/.exec(p);
    const one = (m ? m[2] : p).split(';');
    return Array.from({ length: m ? +m[1] : 1 }, () => one).flat();
  });
  const per = Math.ceil(FRAMES / steps.length);
  let t = 0;
  for (const p0 of steps) {
    const [p, n] = p0.split('@');
    const N = n ? +n : per;
    const port = {};
    for (const b of p.split(',').filter(Boolean)) port[b] = true;
    await call('input', { op: 'set', ports: [port] }, h.session);
    const looks = [];
    for (let f = 1; f <= N; f++) if ((t + f) % EVERY === 0) looks.push({ frame: f, shot: join(dir, `${String(k++).padStart(3, '0')}.png`) });
    t += N;
    await h.looks(N, looks);
  }
  await call('input', { op: 'set', ports: [{}] }, h.session);
  const st = await h.state();
  console.log(JSON.stringify(Object.fromEntries(Object.entries(st).filter(([n]) => /^(game|cursor|view|ui)\./.test(n)))));
} finally {
  await h.close();
}
const gif = join(ROOT, 'out', `${name}.gif`);
spawnSync('convert', ['-delay', String(Math.round(EVERY / 60 * 100)), '-loop', '0', join(dir, '*.png'), '-resize', '960x540', '-layers', 'optimize', gif], { stdio: 'inherit' });
console.log(gif);
