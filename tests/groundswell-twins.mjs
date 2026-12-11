// The same picture on GL and on WebGPU: people in every pose, seen from close and from the normal view (where they are drawn
// with fewer facets), and a wood. The share of pixels that differ plainly between the two must be small. CONTROL: 0.6.0's
// cart (GROUNDSWELL_CART_DIR), whose people lost half their bodies on GL from the normal view on, must fail; and, every
// time, one picture set against the next one must.
//   node tests/groundswell-twins.mjs [--keep <dir>]
import { spawnSync } from 'node:child_process';
import { mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { openCart, ROOT } from './lib/romdev.mjs';
const opt = (k, d) => (process.argv.includes(k) ? process.argv[process.argv.indexOf(k) + 1] : d);
const keep = opt('--keep', ''), dir = keep || join(ROOT, 'out/twins');
mkdirSync(dir, { recursive: true });
const LOOKS = [['close', 0, 0.5], ['normal', 1, 0.2], ['woods', 2, 1]];
for (const gpu of ['gl', 'webgpu']) {
  const h = await openCart('groundswell', { gpu, seed: 1, tag: 'gs-twins' });
  try {
    await h.step(200);
    await h.timeline([{ frame: h.frame + 2, buttons: ['south'], until: h.frame + 8 }, { frame: h.frame + 40, buttons: ['west'], until: h.frame + 44 }, { frame: h.frame + 100, buttons: ['south'], until: h.frame + 104 }], h.frame + 140);
    for (const c of ['part grass 0', 'mini 0', 'goto 80 140', 'poses 2']) await h.command(c);
    for (const [name, step, zoom] of LOOKS) {
      if (name === 'woods') await h.command('poses 0'), await h.command('woods 1');
      await h.command(`step ${step}`), await h.command(`zoom ${zoom}`);
      await h.step(160);
      await h.shot(join(dir, `${name}-${gpu}.png`));
    }
  } finally { await h.close(); }
}
const px = (f) => spawnSync('convert', [f, '-resize', '1920x1080!', '-crop', '1500x680+210+190', '+repage', '-blur', '0x1.5', '-depth', '8', 'rgb:-'], { maxBuffer: 1 << 24 }).stdout;
const apart = (a, b) => { const p = px(join(dir, a)), q = px(join(dir, b)); let n = 0; for (let i = 0; i < p.length; i += 3) if (Math.abs(p[i] - q[i]) + Math.abs(p[i + 1] - q[i + 1]) + Math.abs(p[i + 2] - q[i + 2]) > 90) n++; return 300 * n / p.length; };
let failed = 0;
for (const [name] of LOOKS) {
  const d = apart(`${name}-gl.png`, `${name}-webgpu.png`);
  console.log(`${d < 1.0 ? 'ok  ' : 'FAIL'} ${name}: ${d.toFixed(2)}% of the picture differs between GL and WebGPU`);
  if (d >= 1.0) failed++;
}
const c = apart('close-gl.png', 'normal-webgpu.png');
console.log(`${c > 3 ? 'ok  ' : 'FAIL'} control: two different pictures differ in ${c.toFixed(2)}%`);
if (c <= 3) failed++;
if (!keep) rmSync(dir, { recursive: true, force: true });
process.exit(failed ? 1 : 0);
