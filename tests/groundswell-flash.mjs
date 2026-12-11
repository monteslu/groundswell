// Do the powers strobe? Each one's strike, start to end, checked against the photosensitive flash rules (WCAG 2.3.1 and
// the Harding thresholds) by romdev's frame({op:'flash'}): one call a power, every frame of it. CONTROL, every time:
// the same frames with a strobe over them must fail (romdev runs it with the check).
// The hint over the bar, in each world that brings a power, once it is cast or ten minutes have gone (where 0.6.1's hint
// switched every frame), for half a minute: the flash rules, and the hint's own band of the screen may not change more than 4 times in
// any second. CONTROL, every time: the same frames with the band dimmed and lit again 7.5 times a second must fail; and 0.6.1's cart
// (GROUNDSWELL_CART_DIR) fails it.
// A strait bridged as fast as the pad raises land, where the water pushed aside foamed white across it from one frame to
// the next in 0.6.1: the flash rules, and the strait's mean light (relative luminance, 0 to 1) may rise by at most 0.04
// within a quarter of a second. CONTROL, every time: the same frames with white swelling over the strait in 8 frames must
// fail; and 0.6.1's cart fails it (0.095).
//   node tests/groundswell-flash.mjs [--gpu gl|webgpu] [--only 0,3]
import { readFileSync, rmSync, mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { openCart, call, ROOT } from './lib/romdev.mjs';
const opt = (k, d) => (process.argv.includes(k) ? process.argv[process.argv.indexOf(k) + 1] : d);
const gpu = opt('--gpu', 'webgpu');
const POWERS = [['landbreak', 560], ['mire', 500], ['champion', 900], ['firemount', 1500], ['great tide', 1500], ['call', 4200],
  // the last battle as it is joined, and with a power cast into the thick of it
  ['battle', 1500], ['battle, landbreak', 900], ['battle, firemount', 1500],
  // the hint, in the six worlds that bring a power (9 to 14)
  ['hint, Table Rock', 1800], ['hint, Sallow Fen', 1800], ['hint, Hearthmoor', 1800], ['hint, The Kettle', 1800], ['hint, Low Country', 1800], ['hint, Far Lights', 1800],
  // a bridge raised out of the sea across a strait as fast as the pad will do it (a point every 11 frames)
  ['strait raised fast', 317]];
const HINTS = 9, STRAIT = 15;
const only = opt('--only', POWERS.map((_, i) => i).join(',')).split(',').map(Number);

// how often the hint's band of the screen (the line over the bar, 868 to 930 of 1080, the middle three fifths) changes:
// the most changes in any second, a change being a frame whose band differs from the last one's by more than 6 of 255 on
// average. With `strobe`, the control: every other four frames' band dimmed to 40%.
// the strait's (the middle of the picture) mean relative luminance, frame by frame, and its steepest rise within 15 frames;
// with `wash`, the control: white mixed in over it from frame 100, to half in 8 frames
function straitRise(file, wash = false) {
  const b = readFileSync(file);
  const W = b.readUInt32LE(4), H = b.readUInt32LE(8), F = (b.length - 16) / (W * H * 3);
  const lin = (v) => { v /= 255; return v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4; };
  const L = [];
  for (let f = 0; f < F; f++) {
    const o = 16 + f * W * H * 3, k = wash ? Math.min(0.5, Math.max(0, (f - 100) / 16)) : 0;
    let sum = 0, n = 0;
    for (let y = Math.round(H * 0.12); y < Math.round(H * 0.6); y++)
      for (let x = Math.round(W * 0.35); x < Math.round(W * 0.65); x++) {
        const i = o + (y * W + x) * 3;
        sum += (1 - k) * (0.2126 * lin(b[i]) + 0.7152 * lin(b[i + 1]) + 0.0722 * lin(b[i + 2])) + k;
        n++;
      }
    L.push(sum / n);
  }
  let worst = 0, at = -1;
  for (let f = 1; f < F; f++) for (let e = Math.max(0, f - 15); e < f; e++) if (L[f] - L[e] > worst) worst = L[f] - L[e], at = f;
  return { worst, at };
}
function bandChanges(file, strobe = false) {
  const b = readFileSync(file);
  const W = b.readUInt32LE(4), H = b.readUInt32LE(8), F = (b.length - 16) / (W * H * 3);
  const y0 = Math.round((H * 868) / 1080), y1 = Math.round((H * 930) / 1080), x0 = Math.round(W * 0.2), x1 = Math.round(W * 0.8);
  const band = (f) => {
    const o = 16 + f * W * H * 3, out = [];
    for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) { const i = o + (y * W + x) * 3; out.push(b[i] + b[i + 1] + b[i + 2]); }
    return out;
  };
  const ch = [], ds = [];
  let prev = null;
  for (let f = 0; f < F; f++) {
    const cur = band(f).map((v) => (strobe && f % 8 >= 4 ? v * 0.4 : v));
    if (prev) { let d = 0; for (let i = 0; i < cur.length; i++) d += Math.abs(cur[i] - prev[i]); ds.push(d / cur.length / 3); ch.push(d / cur.length / 3 > 6 ? 1 : 0); }
    prev = cur;
  }
  let most = 0, at = -1;
  for (let f = 0; f + 60 <= ch.length; f++) { const n = ch.slice(f, f + 60).reduce((a, c) => a + c, 0); if (n > most) most = n, at = f; }
  ds.sort((a, b) => a - b);
  return { most, at, frames: F, p50: ds[ds.length >> 1]?.toFixed(1), p99: ds[Math.floor(ds.length * 0.99)]?.toFixed(1) };
}

let failed = 0;
const dir = join(ROOT, 'out/flash');
mkdirSync(dir, { recursive: true });
for (const p of only) {
  const [name, frames] = POWERS[p];
  const h = await openCart('groundswell', { gpu, seed: 1, tag: `gs-flash-${p}` });
  const dump = join(dir, `hint-${p}-${gpu}.cwfd`);
  try {
    await h.step(200);
    await h.timeline([{ frame: h.frame + 2, buttons: ['south'], until: h.frame + 8 }, { frame: h.frame + 40, buttons: ['west'], until: h.frame + 44 }, { frame: h.frame + 100, buttons: ['south'], until: h.frame + 104 }], h.frame + 140);
    if (p === STRAIT) {
      // The Skerries a few minutes in, the cursor where the home island looks across to the next; then a point raised
      // every 11 frames along the way over (A held 8 frames of each), the frames captured from the first press
      for (const c of ['world 2', 'warp 150', 'warp 140', 'mana 900', 'goto 70.5 118.8', 'step 1']) await h.command(c);
      await h.step(300);
      await h.command('goto 70.8 116.2');
      await h.step(40);
      const A = { input: { ports: [{ south: true }] } }, none = { input: { ports: [{}] } }, steps = [], commandsAt = [];
      for (let i = 2, f = 0; i <= 8; i++, f += 11) commandsAt.push({ frame: f, command: `goto ${(69 + i * 0.75).toFixed(2)} ${(117.5 - i * 0.6).toFixed(2)}` }), steps.push({ ...A, frames: 8 }, { ...none, frames: 3 });
      steps.push({ ...none, frames: 1 });
      const before = await h.command('mana');
      const r = await call('frame', { op: 'flash', frames, downscale: 8, steps, commandsAt, path: dump }, h.session, { timeoutMs: 1500000 });
      const spent = before.mana - (await h.command('mana')).mana;
      const ok = (r.pass === true || r.result?.pass === true) && r.control?.failsAsItMust === true;
      const rise = straitRise(dump), control = straitRise(dump, true);
      const gentle = rise.worst <= 0.04, controlFails = control.worst > 0.04, raised = spent > 20;
      console.log(`${ok && gentle && controlFails && raised ? 'ok  ' : 'FAIL'} ${name} on ${gpu}: flash ${r.verdict} (${r.summary}); the strait's light rises ${rise.worst.toFixed(3)} at most in a quarter second (at frame ${rise.at}; at most 0.04); control ${control.worst.toFixed(3)} (must be over 0.04); mana spent raising ${spent} (must be over 20)`);
      if (!(ok && gentle && controlFails && raised)) failed++;
      continue;
    }
    if (p >= HINTS) {
      // a minute of the newcomer bot (the hints move on), the world's power cast, then mana
      // for more than one power
      for (const c of [`world ${p}`, 'warp 60']) await h.command(c);
      const at = await h.state(), cast = await h.command(`power ${p - HINTS} ${Math.round(at['rival.x'])} ${Math.round(at['rival.z'])} 0`); /* (its power, on the rival: the champion cannot always go) */
      if (p === 14) await h.command('clock 610'); /* (the Call cannot be cast so early: ten minutes on, the others are shown) */
      await h.command('mana 420'), await h.command('step 0'); /* (close: its people in motion, or the flash check's frames would be too still to prove anything) */
      await h.step(150); /* (the view settled) */
      const r = await call('frame', { op: 'flash', frames, downscale: 8, path: dump }, h.session, { timeoutMs: 1500000 });
      const ok = (r.pass === true || r.result?.pass === true) && r.control?.failsAsItMust === true;
      const band = bandChanges(dump), control = bandChanges(dump, true);
      const steady = band.most <= 4, controlFails = control.most > 4;
      if (process.argv.includes('--shots')) await h.shot(join(ROOT, 'out', `flash-${p}-${gpu}.png`));
      console.log(`${ok && steady && controlFails ? "ok  " : "FAIL"} ${name} on ${gpu}: flash ${r.verdict} (${r.summary}${r.problems?.length ? "; " + r.problems.join("; ") : ""}); the hint's band changes ${band.most} times in its busiest second (at frame ${band.at}; at most 4; a frame's change in it: median ${band.p50}, 99th ${band.p99} of 255); control ${control.most} (must be over 4); its power cast ${cast.cast}`);
      if (!(ok && steady && controlFails)) failed++;
      continue;
    }
    // the Call needs a match well under way; the champion is set down by the cursor (there is no dry way to walk yet)
    if (p === 5) for (const c of ['seed 2', 'rival 1', 'warp 150', 'warp 150', 'warp 120', 'goto 128 128']) await h.command(c);
    else if (p > 5) { await h.command('seed 2'); await h.command('clash 65 65 20'); }
    else await h.command('showcase');
    await h.step(200);
    const did = p === 6 ? { cast: 1, battle: await h.command('where') } : await h.command(p > 6 ? `power ${p === 7 ? 0 : 3} 128 128 1` : p === 2 ? 'hero -1.5 1.5' : p === 5 ? 'power 5 128 128 0' : `power ${p} 66 130 1`);
    if (!(did.cast > 0 || did.walker >= 0)) { failed++; console.log(`FAIL ${name} on ${gpu}: not cast, so nothing was checked: ${JSON.stringify(did)}`); continue; }
    if (process.argv.includes('--shots')) { if (p < 6) await h.step(300); await h.shot(join(ROOT, 'out', `flash-${p}-${gpu}.png`)); }
    const r = await call('frame', { op: 'flash', frames, downscale: 8 }, h.session, { timeoutMs: 1500000 });
    const ok = r.pass === true || r.result?.pass === true;
    const control = !(r.control?.failsAsItMust === true);
    console.log(`${ok && control === false ? 'ok  ' : 'FAIL'} ${name} on ${gpu}: ${frames} frames, ${JSON.stringify({ pass: r.pass, problems: r.problems, worst: r.worst ?? r.summary, control }).slice(0, 600)}`);
    if (!ok || control !== false) failed++, console.log(JSON.stringify(r).slice(0, 1500));
  } finally { await h.close(); rmSync(dump, { force: true }); }
}
process.exit(failed ? 1 : 0);
