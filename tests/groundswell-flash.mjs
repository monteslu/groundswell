// Do the powers strobe? Each one's strike, start to end, checked against the photosensitive flash rules (WCAG 2.3.1 and
// the Harding thresholds) by romdev's frame({op:'flash'}): one call a power, every frame of it. CONTROL, every time:
// the same frames with a strobe over them must fail (romdev runs it with the check).
//   node tests/groundswell-flash.mjs [--gpu gl|webgpu] [--only 0,3]
import { openCart, call } from './lib/romdev.mjs';
const opt = (k, d) => (process.argv.includes(k) ? process.argv[process.argv.indexOf(k) + 1] : d);
const gpu = opt('--gpu', 'webgpu');
const POWERS = [['landbreak', 560], ['mire', 500], null, ['firemount', 1500], ['great tide', 1500]];
const only = opt('--only', '0,1,3,4').split(',').map(Number);
let failed = 0;
for (const p of only) {
  const [name, frames] = POWERS[p];
  const h = await openCart('groundswell', { gpu, seed: 1, tag: `gs-flash-${p}` });
  try {
    await h.step(200);
    await h.timeline([{ frame: h.frame + 2, buttons: ['south'], until: h.frame + 8 }, { frame: h.frame + 40, buttons: ['west'], until: h.frame + 44 }, { frame: h.frame + 100, buttons: ['south'], until: h.frame + 104 }], h.frame + 140);
    await h.command('showcase');
    await h.step(200);
    await h.command(`power ${p} 66 130 1`);
    const r = await call('frame', { op: 'flash', frames, downscale: 8 }, h.session, { timeoutMs: 1500000 });
    const ok = r.pass === true || r.result?.pass === true;
    const control = !(r.control?.failsAsItMust === true);
    console.log(`${ok && control === false ? 'ok  ' : 'FAIL'} ${name} on ${gpu}: ${frames} frames, ${JSON.stringify({ pass: r.pass, problems: r.problems, worst: r.worst ?? r.summary, control }).slice(0, 600)}`);
    if (!ok || control !== false) failed++, console.log(JSON.stringify(r).slice(0, 1500));
  } finally { await h.close(); }
}
process.exit(failed ? 1 : 0);
