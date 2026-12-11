// Nothing floats: the bot's game on romdev, swept over both peoples' islands (the view jumped across them) at three
// moments, every drawn home, tree and walker measured against the land as shown, and every person's legs and arms
// against its body. CONTROLS: everything lifted half a metre, and people bent at the feet instead of the hip, must fail.   node tests/groundswell-grounding.mjs [--gpu gl|webgpu]
import { openCart } from './lib/romdev.mjs';
const gpu = process.argv.includes('--gpu') ? process.argv[process.argv.indexOf('--gpu') + 1] : 'webgpu';
const KINDS = { homes: 0.03, trees: 0.03, legs: 0.08, hips: 0.03, shoulders: 0.03 }; /* metres: a step's bob; a joint's give */
const bad = (g) => Object.keys(KINDS).filter((k) => g[k] > KINDS[k]);
const h = await openCart('groundswell_auto', { gpu, tag: 'gs-ground' });
let failed = 0;
try {
  await h.step(260);
  for (const when of [1200, 5400, 7200]) {
    await h.step(when);
    const worst = { checked: 0 };
    for (const x of [64, 92, 164, 192])
      for (const z of [104, 128, 152]) {
        await h.command(`goto ${x} ${z}`);
        await h.step(12);
        const g = { ...(await h.command('grounding')), ...(await h.command('joints')), checked: 0 };
        worst.people = (worst.people ?? 0) + (await h.command('joints')).checked, g.checked = (await h.command('grounding')).checked;
        for (const k of Object.keys(KINDS)) worst[k] = Math.max(worst[k] ?? -9, g[k]);
        worst.checked += g.checked;
      }
    const b = bad(worst);
    console.log(`${b.length || worst.checked < 100 ? 'FAIL' : 'ok  '} grounding at frame ${h.frame}: ${JSON.stringify(worst)}${b.length ? ` floating: ${b}` : ''}`);
    if (b.length || worst.checked < 100) failed++;
  }
  /* worlds of the campaign: cliffs, tables, fen, snow, the ring; and its map */
  for (const w of [4, 6, 8, 9, 10, 'map']) {
    await h.command(w === 'map' ? 'chart 20' : `world ${w}`);
    if (w !== 'map') await h.command('warp 140');
    await h.step(240);
    const c = (await h.state()), worst = { checked: 0 }, x0 = Math.round(c['cursor.x']), z0 = Math.round(c['cursor.z']);
    for (const [dx, dz] of w === 'map' ? [[0, 0]] : [[0, 0], [14, 0], [-14, 8], [0, -16]]) {
      if (w !== 'map') await h.command(`goto ${x0 + dx} ${z0 + dz}`), await h.step(12);
      const g = { ...(await h.command('grounding')), checked: 0 };
      worst.checked += (await h.command('grounding')).checked;
      for (const k of Object.keys(KINDS)) worst[k] = Math.max(worst[k] ?? -9, g[k] ?? -9);
    }
    const b = bad(worst);
    console.log(`${b.length || worst.checked < 20 ? 'FAIL' : 'ok  '} grounding in world ${w}: ${JSON.stringify(worst)}${b.length ? ` floating: ${b}` : ''}`);
    if (b.length || worst.checked < 20) failed++;
  }
  await h.command('world 1');
  await h.command('warp 60');
  await h.step(120);
  const c = await h.command('grounding 0.6');
  console.log(`${bad(c).length ? 'ok   control fails as it must' : 'FAIL control passed'}: ${JSON.stringify(c)}`);
  if (!bad(c).length) failed++;
  await h.command('joints old');
  await h.step(4);
  const j = await h.command('joints old');
  console.log(`${bad(j).length ? 'ok   control fails as it must' : 'FAIL control passed'} (people bent at the feet): ${JSON.stringify(j)}`);
  if (!bad(j).length) failed++;
} finally { await h.close(); }
process.exit(failed ? 1 : 0);
