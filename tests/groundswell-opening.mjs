// The opening that shows the cursor behind a home shows the ground there, never a black hole: the cursor set among
// a match's castles, the pixels about it read off the picture.
// The old build (GROUNDSWELL_CART_DIR) is the control that must fail.
//   node tests/groundswell-opening.mjs [--gpu gl|webgpu] [--keep <dir>]
import { spawnSync } from 'node:child_process';
import { mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { openCart, ROOT } from './lib/romdev.mjs';
const opt = (k, d) => (process.argv.includes(k) ? process.argv[process.argv.indexOf(k) + 1] : d);
const gpu = opt('--gpu', 'webgpu'), keep = opt('--keep', ''), dir = keep || join(ROOT, 'out/opening');
mkdirSync(dir, { recursive: true });
let failed = 0, opened = 0;
const h = await openCart('groundswell', { gpu, seed: 1, tag: 'gs-opening' });
const black = (f) => { const px = spawnSync('convert', [f, '-resize', '1920x1080!', '-crop', '960x700+480+150', '+repage', '-colorspace', 'Gray', '-depth', '8', 'gray:-'], { maxBuffer: 1 << 24 }).stdout; let n = 0; for (const v of px) if (v < 9) n++; return n; };
try {
  await h.step(200);
  await h.timeline([{ frame: h.frame + 2, buttons: ['south'], until: h.frame + 8 }, { frame: h.frame + 40, buttons: ['west'], until: h.frame + 44 }, { frame: h.frame + 100, buttons: ['south'], until: h.frame + 104 }], h.frame + 140);
  await h.command('warp 150');
  await h.command('warp 20');
  await h.command('mini 0');
  for (const [z, name] of [[1, 'normal'], [0, 'close']])
    for (const [x, zz] of [[112, 131], [110, 125], [106, 128], [102, 128]]) {
      await h.command(`step ${z}`);
      await h.command(`goto ${x} ${zz}`);
      await h.step(160);
      const f = join(dir, `${name}-${x}.png`);
      await h.shot(f);
      const n = black(f), show = (await h.state())['view.opening'];
      if (show !== undefined && show > 0) opened++;
      console.log(`${n > 8000 ? 'FAIL' : 'ok  '} ${name} behind (${x}, ${zz}): ${n} black pixels of ${960 * 700}${show !== undefined ? `, open ${show}%` : ''}`);
      if (n > 8000) failed++;
    }
} finally { await h.close(); }
if (!keep) rmSync(dir, { recursive: true, force: true });
process.exit(failed ? 1 : 0);
