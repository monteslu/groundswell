// Nothing floats: the bot's game on romdev, swept over both peoples' islands (the view jumped across them) at three
// moments, and in worlds of the campaign, every drawn home, tree and walker measured against the land as shown, and every person's legs and arms
// against its body (a row where no person was measured fails). CONTROLS: everything lifted half a metre, people six centimetres into the ground, and people bent at the feet instead of the hip, must fail. The families' stones stand off fields, yards and paths, on level ground (CONTROL: where they were first put, some would not).   node tests/groundswell-grounding.mjs [--gpu gl|webgpu]
import { openCart } from './lib/romdev.mjs';
const gpu = process.argv.includes('--gpu') ? process.argv[process.argv.indexOf('--gpu') + 1] : 'webgpu';
const KINDS = { homes: 0.03, trees: 0.03, legs: 0.08, deep: 0.04, hips: 0.03, shoulders: 0.03 }; /* metres: a step's bob; a joint's give */
const bad = (g) => Object.keys(KINDS).filter((k) => g[k] > KINDS[k]);
/* a row whose people were never there to measure cannot pass on them */
const unseen = (g) => !(g.people > 0) || !(g.hips >= 0) || !(g.shoulders >= 0) || !(g.legs > -1);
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
        const m = await h.command('grounding'), j = await h.command('joints'), g = { ...m, ...j, checked: m.checked };
        worst.people = (worst.people ?? 0) + j.checked;
        for (const k of Object.keys(KINDS)) worst[k] = Math.max(worst[k] ?? -9, g[k]);
        worst.checked += g.checked;
      }
    const b = bad(worst);
    console.log(`${b.length || worst.checked < 100 || unseen(worst) ? 'FAIL' : 'ok  '} grounding at frame ${h.frame}: ${JSON.stringify(worst)}${b.length ? ` floating: ${b}` : ''}`);
    if (b.length || worst.checked < 100 || unseen(worst)) failed++;
  }
  /* worlds of the campaign: cliffs, tables, fen, snow, the ring; and its map */
  for (const w of [4, 6, 8, 9, 10, 'map']) {
    await h.command(w === 'map' ? 'chart 20' : `world ${w}`);
    if (w !== 'map') await h.command('warp 140');
    await h.step(240);
    const c = (await h.state()), worst = { checked: 0 }, x0 = Math.round(c['cursor.x']), z0 = Math.round(c['cursor.z']);
    for (const [dx, dz] of w === 'map' ? [[0, 0]] : [[0, 0], [14, 0], [-14, 8], [0, -16]]) {
      if (w !== 'map') await h.command(`goto ${x0 + dx} ${z0 + dz}`), await h.step(12);
      const m = await h.command('grounding'), j = await h.command('joints'), g = { ...m, ...j };
      worst.checked += m.checked, worst.people = (worst.people ?? 0) + j.checked;
      for (const k of Object.keys(KINDS)) worst[k] = Math.max(worst[k] ?? -9, g[k] ?? -9);
    }
    const b = bad(worst);
    console.log(`${b.length || worst.checked < 20 || unseen(worst) ? 'FAIL' : 'ok  '} grounding in world ${w}: ${JSON.stringify(worst)}${b.length ? ` floating: ${b}` : ''}`);
    if (b.length || worst.checked < 20 || unseen(worst)) failed++;
  }
  const none = { checked: 900, homes: -1, trees: -0.1, legs: -1, hips: -9, shoulders: -9 };
  console.log(`${unseen(none) ? 'ok   control fails as it must' : 'FAIL control passed'} (a row with nobody measured)`);
  if (!unseen(none)) failed++;
  await h.command('world 1');
  await h.command('warp 60');
  await h.step(120);
  const c = await h.command('grounding 0.6');
  console.log(`${bad(c).length ? 'ok   control fails as it must' : 'FAIL control passed'}: ${JSON.stringify(c)}`);
  if (!bad(c).length) failed++;
  const under = await h.command('grounding -0.06');
  console.log(`${bad(under).includes('deep') ? 'ok   control fails as it must' : 'FAIL control passed'} (everybody six centimetres into the ground): ${JSON.stringify(under)}`);
  if (!bad(under).includes('deep')) failed++;
  await h.command('joints old');
  await h.step(4);
  const j = await h.command('joints old');
  console.log(`${bad(j).length ? 'ok   control fails as it must' : 'FAIL control passed'} (people bent at the feet): ${JSON.stringify(j)}`);
  if (!bad(j).length) failed++;
  // the families' stones, in two worlds of the voyage once their homes have grown: none on a field, a yard, a path, a home,
  // water or a slope (and so grounded on level ground). CONTROL: where they were first put, by then, some are
  for (const [w, won] of [[3, 2], [7, 6]]) {
    await h.command(`chart ${won} 3`), await h.command(`world ${w}`);
    await h.command('warp 150'), await h.command('warp 150');
    const at = await h.command('stones');
    await h.command(`goto ${at.first[0]} ${at.first[1]}`), await h.command('step 0');
    await h.step(90);
    const s = await h.command('stones');
    const ok = s.stones > 0 && s.near > 0 && s.bad === 0, control = s.bad_where_first_put > 0;
    console.log(`${ok && control ? 'ok  ' : 'FAIL'} the stones in world ${w}: ${s.near} of ${s.stones} in view, ${s.bad} on a field, a yard, a path, a home, water or a slope; control: ${s.bad_where_first_put} would be where they were first put (must be some)`);
    if (!(ok && control)) failed++;
  }
} finally { await h.close(); }
process.exit(failed ? 1 : 0);
