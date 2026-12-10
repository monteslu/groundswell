// Nothing floats: the bot's game on romdev, swept over both peoples' islands (the view jumped across them) at three
// moments, every drawn home, tree and walker measured against the land as shown. CONTROL: everything lifted half a
// metre must fail.   node tests/groundswell-grounding.mjs [--gpu gl|webgpu]
import { openCart } from './lib/romdev.mjs';
const gpu = process.argv.includes('--gpu') ? process.argv[process.argv.indexOf('--gpu') + 1] : 'webgpu';
const KINDS = { homes: 0.03, trees: 0.03, legs: 0.08 }; /* metres: a step's bob */
const bad = (g) => Object.keys(KINDS).filter((k) => g[k] > KINDS[k]);
const h = await openCart('groundswell_auto', { gpu, tag: 'gs-ground' });
let failed = 0;
try {
  await h.step(260);
  for (const when of [1200, 5400, 7200]) {
    await h.step(when);
    const worst = { checked: 0 };
    for (const x of [24, 40, 88, 104])
      for (const z of [44, 64, 84]) {
        await h.command(`goto ${x} ${z}`);
        await h.step(12);
        const g = await h.command('grounding');
        for (const k of Object.keys(KINDS)) worst[k] = Math.max(worst[k] ?? -9, g[k]);
        worst.checked += g.checked;
      }
    const b = bad(worst);
    console.log(`${b.length || worst.checked < 100 ? 'FAIL' : 'ok  '} grounding at frame ${h.frame}: ${JSON.stringify(worst)}${b.length ? ` floating: ${b}` : ''}`);
    if (b.length || worst.checked < 100) failed++;
  }
  const c = await h.command('grounding 0.6');
  console.log(`${bad(c).length ? 'ok   control fails as it must' : 'FAIL control passed'}: ${JSON.stringify(c)}`);
  if (!bad(c).length) failed++;
} finally { await h.close(); }
process.exit(failed ? 1 : 0);
