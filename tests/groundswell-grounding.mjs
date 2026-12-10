// Nothing floats: the bot's game on romdev, swept over the whole world (the view jumped across it in a grid) at three
// moments, every drawn tent, wall, tower, tree and walker measured against the land as shown. CONTROL: everything
// lifted half a metre must fail.   node tests/groundswell-grounding.mjs [--gpu gl|webgpu]
import { openCart } from './lib/romdev.mjs';
const gpu = process.argv.includes('--gpu') ? process.argv[process.argv.indexOf('--gpu') + 1] : 'webgpu';
const MAX = 0.03; /* metres: a step's bob */
const KINDS = ['tents', 'walls', 'towers', 'trees', 'legs'];
const bad = (g) => KINDS.filter((k) => g[k] > (k === 'legs' ? 0.08 : MAX));
const h = await openCart('groundswell_auto', { gpu, tag: 'gs-ground' });
let failed = 0;
try {
  await h.step(260);
  for (const when of [1200, 3600, 3600]) {
    await h.step(when);
    const worst = { checked: 0 };
    for (let z = 24; z <= 104; z += 40)
      for (let x = 24; x <= 104; x += 40) {
        await h.command(`goto ${x} ${z}`);
        await h.step(30);
        const g = await h.command('grounding');
        for (const k of KINDS) worst[k] = Math.max(worst[k] ?? -9, g[k]);
        worst.checked += g.checked;
      }
    const b = bad(worst);
    console.log(`${b.length ? 'FAIL' : 'ok  '} grounding at frame ${h.frame}: ${JSON.stringify(worst)}${b.length ? ` floating: ${b}` : ''}`);
    if (b.length) failed++;
  }
  const c = await h.command('grounding 0.5');
  console.log(`${bad(c).length ? 'ok   control fails as it must' : 'FAIL control passed'}: ${JSON.stringify(c)}`);
  if (!bad(c).length) failed++;
} finally { await h.close(); }
process.exit(failed ? 1 : 0);
