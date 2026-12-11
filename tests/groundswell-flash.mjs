// Do the powers strobe? Each one's strike, start to end, checked against the photosensitive flash rules (WCAG 2.3.1 and
// the Harding thresholds) by romdev's frame({op:'flash'}): one call a power, every frame of it. CONTROL, every time:
// the same frames with a strobe over them must fail (romdev runs it with the check).
//   node tests/groundswell-flash.mjs [--gpu gl|webgpu] [--only 0,3]
import { join } from 'node:path';
import { openCart, call, ROOT } from './lib/romdev.mjs';
const opt = (k, d) => (process.argv.includes(k) ? process.argv[process.argv.indexOf(k) + 1] : d);
const gpu = opt('--gpu', 'webgpu');
const POWERS = [['landbreak', 560], ['mire', 500], ['champion', 900], ['firemount', 1500], ['great tide', 1500], ['call', 4200],
  // the last battle as it is joined, and with a power cast into the thick of it
  ['battle', 1500], ['battle, landbreak', 900], ['battle, firemount', 1500]];
const only = opt('--only', '0,1,2,3,4,5,6,7,8').split(',').map(Number);
let failed = 0;
for (const p of only) {
  const [name, frames] = POWERS[p];
  const h = await openCart('groundswell', { gpu, seed: 1, tag: `gs-flash-${p}` });
  try {
    await h.step(200);
    await h.timeline([{ frame: h.frame + 2, buttons: ['south'], until: h.frame + 8 }, { frame: h.frame + 40, buttons: ['west'], until: h.frame + 44 }, { frame: h.frame + 100, buttons: ['south'], until: h.frame + 104 }], h.frame + 140);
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
  } finally { await h.close(); }
}
process.exit(failed ? 1 : 0);
