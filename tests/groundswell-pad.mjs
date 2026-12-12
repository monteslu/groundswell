// Groundswell on the pad alone, on romdev (127.0.0.1:7331), GL and WebGPU: the shipped cart from its title. One
// control at a time, the state read after each: Play opens the campaign's map, A goes ashore and B comes back, X is a single match; the d-pad moves the cursor (and the stick the same way); A
// raises, B lowers; the shoulders step the view out and in; Y jumps to a point of interest; X goes to the bar, the d-pad moves
// along it, A picks a mode, B comes back; the flag tool then A plants the flag; X goes round: the bar, then the small map
// in the corner (its cursor starts where the view is; the stick moves it fast, most of the world in three quarters of a
// second; B comes back), then the land again. A whole jump is timed: X, X, the stick across the world, A, and the view
// stands where the map's cursor was, the focus on the land, nothing shaped, within a second and a half of the first
// press. A tap on the small map takes the view to that place. Select is no second way to it: it does nothing. Start
// pauses. CONTROL: the same without the press that starts play; nothing may move.
//   node tests/groundswell-pad.mjs [--gpu gl|webgpu|both]
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { openCart, call, ROOT } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
const gpuArg = argv.includes('--gpu') ? argv[argv.indexOf('--gpu') + 1] : 'both';
const gpus = gpuArg === 'both' ? ['webgpu', 'gl'] : [gpuArg];
const OUT = join(ROOT, 'out/pad');
mkdirSync(OUT, { recursive: true });

async function run(gpu, start) {
  const h = await openCart('groundswell', { gpu, tag: `gs-pad-${start ? 'play' : 'control'}` });
  const got = {};
  try {
    const press = async (button, hold = 4, after = 10) => { const f = h.frame + 2; await h.timeline([{ frame: f, buttons: [button], until: f + hold }], f + hold + after); };
    const stick = async (lx, ly, hold) => {
      await call('input', { op: 'set', ports: [{ axes: { lx, ly } }] }, h.session);
      await h.step(hold);
      await call('input', { op: 'set', ports: [{}] }, h.session);
      await h.step(10);
    };
    await h.step(200); /* the loading */
    if (start) await press('south', 4, 60);
    let s = await h.state();
    got.playing = s['game.playing'], got.chart = s['ui.focus'];
    if (start) {
      /* the campaign's map: A goes ashore (the world's panel), B comes back to it, X is a single match */
      await press('south', 4, 90);
      s = await h.state();
      got.ashore = [s['campaign.world'], s['ui.focus']];
      await press('east', 4, 90);
      got.again = (await h.state())['ui.focus'];
      await press('west', 4, 90);
      s = await h.state();
    }
    got.panel = s['ui.focus'];
    if (start) {
      /* the panel a match begins with: the d-pad picks the rival, A begins */
      await press('right', 4, 10);
      got.picked = (await h.state())['rival.level'];
      await press('left', 4, 10);
      await press('south', 4, 30);
      s = await h.state();
    }
    got.begun = s['ui.focus'];
    const c0 = [s['cursor.fx'], s['cursor.fz']];
    await press('right', 40);
    s = await h.state();
    got.dpadMoved = Math.hypot(s['cursor.fx'] - c0[0], s['cursor.fz'] - c0[1]);
    const c1 = [s['cursor.fx'], s['cursor.fz']];
    await stick(0, -1, 40);
    s = await h.state();
    got.stickMoved = Math.hypot(s['cursor.fx'] - c1[0], s['cursor.fz'] - c1[1]);
    const sh0 = s['game.shaped'];
    await press('south', 70);
    s = await h.state();
    got.raised = s['game.shaped'] - sh0;
    const sh1 = s['game.shaped'];
    await press('east', 70);
    s = await h.state();
    got.lowered = s['game.shaped'] - sh1;
    await press('l', 4, 60);
    got.out = (await h.state())['view.step'];
    await press('r', 4, 30);
    await press('r', 4, 60);
    got.in = (await h.state())['view.step'];
    await press('l', 4, 60);
    s = await h.state();
    got.zoomed = Math.hypot(s['cursor.fx'] - c1[0], s['cursor.fz'] - c1[1]) - got.stickMoved; /* the cursor stays on the land */
    s = await h.state();
    const c2 = [s['cursor.fx'], s['cursor.fz']];
    await press('north', 4, 10);
    s = await h.state();
    got.poiMoved = Math.hypot(s['cursor.fx'] - c2[0], s['cursor.fz'] - c2[1]);
    await press('west');
    got.bar = (await h.state())['ui.focus'];
    await press('right'); /* Settle to Gather */
    await press('south');
    s = await h.state();
    got.mode = s['game.mode'], got.item = s['ui.item'];
    await press('east');
    got.back = (await h.state())['ui.focus'];
    await press('west');
    for (let i = 0; i < 4; i++) await press('right'); /* Gather to the level tool */
    await press('south');
    got.levelling = (await h.state())['ui.levelling'];
    await press('east');
    got.put = (await h.state())['ui.levelling'];
    await press('west');
    await press('left'); /* and back to the flag tool */
    await press('south');
    got.placing = (await h.state())['ui.placing'];
    await press('south');
    s = await h.state();
    got.flag = s['game.flag'], got.flagMode = s['game.mode'];
    await h.shot(join(OUT, `${gpu}-${start ? 'play' : 'control'}-flag.png`));
    /* the bar button goes round: the bar, the small map, the land; on the map the stick moves its cursor, B comes back */
    const quick = async (button, hold = 3) => { const f = h.frame + 1; await h.timeline([{ frame: f, buttons: [button], until: f + hold }], f + hold + 2); };
    /* the stick pushed from the map's cursor toward the far side of the world: the map lies as the view does, the
     * stick's right along (1, -1) of the tiles and its down along (1, 1) */
    const far = (m) => { const dx = 256 - 2 * m[0], dz = 256 - 2 * m[1], lx = dx - dz, ly = dx + dz, l = Math.hypot(lx, ly) || 1; return [lx / l, ly / l]; };
    const push = async (m, hold) => {
      const [lx, ly] = far(m);
      await call('input', { op: 'set', ports: [{ axes: { lx, ly } }] }, h.session);
      await h.step(hold);
      await call('input', { op: 'set', ports: [{}] }, h.session);
      await h.step(2);
    };
    await press('west');
    got.cycle = [(await h.state())['ui.focus']];
    await press('west', 4, 20);
    s = await h.state();
    got.cycle.push(s['ui.focus']);
    const m0 = [s['ui.map_x'], s['ui.map_z']];
    got.mapStart = Math.round(Math.hypot(m0[0] - s['cursor.fx'], m0[1] - s['cursor.fz']) * 10) / 10; /* (it starts where the view is) */
    await push(m0, 45);
    s = await h.state();
    got.mapMoved = Math.round(Math.hypot(s['ui.map_x'] - m0[0], s['ui.map_z'] - m0[1]));
    await h.shot(join(OUT, `${gpu}-${start ? 'play' : 'control'}-minimap.png`));
    await press('east');
    got.mapBack = (await h.state())['ui.focus'];
    /* the press that jumps shapes nothing: a jump to where the view already is, on the people's own ground, A held a sixth
     * of a second. CONTROL: the same press on the land, at the same place, raises it */
    if (start) await h.command('mana 400'), await h.command(`goto ${c1[0]} ${c1[1]}`); /* (the raising above spent the mana, and it was there the land rose: the one thing here the pad does not do) */
    await h.step(10);
    const held = async (button, n) => { await call('input', { op: 'set', ports: [{ [button]: true }] }, h.session); await h.step(n); await call('input', { op: 'set', ports: [{}] }, h.session); await h.step(2); };
    const plain0 = (await h.state())['game.shaped_mine'];
    await held('south', 10);
    await h.step(30);
    s = await h.state();
    got.plainShaped = s['game.shaped_mine'] - plain0;
    const mine0 = s['game.shaped_mine'];
    await quick('west');
    await quick('west');
    await held('south', 10);
    await h.step(30);
    s = await h.state();
    got.jumpShaped = [s['ui.focus'], s['game.shaped_mine'] - mine0];
    /* a whole jump, timed from the first press: X, X, the stick across, A */
    const f0 = h.frame, at0 = [s['cursor.fx'], s['cursor.fz']];     await quick('west');
    await quick('west');
    await push(at0, 40);
    s = await h.state();
    const to = [s['ui.map_x'], s['ui.map_z']];
    await quick('south');
    const frames = h.frame - f0;
    s = await h.state();
    got.jump = { frames, seconds: Math.round(frames / 6) / 10, presses: 3, focus: s['ui.focus'], off: Math.round(Math.hypot(s['cursor.fx'] - to[0], s['cursor.fz'] - to[1]) * 10) / 10, went: Math.round(Math.hypot(to[0] - at0[0], to[1] - at0[1])) };
    await h.step(40);
    await h.shot(join(OUT, `${gpu}-${start ? 'play' : 'control'}-jumped.png`));
    for (let i = 0; i < 3; i++) await press('west', 4, 12);
    got.cycle.push((await h.state())['ui.focus']);
    await h.step(50); /* (the small map back to its size at rest) */
    /* a tap on the small map (at rest its middle is at 1719, 279 of the canvas, a tile 0.9115 pixels): 60 pixels right of
     * the middle of the world is the tile (174.5, 81.5) */
    await call('input', { op: 'pointer', x: 1779, y: 279, left: true }, h.session);
    await h.step(4);
    await call('input', { op: 'pointer', x: 1779, y: 279, left: false }, h.session);
    await h.step(10);
    s = await h.state();
    got.tap = [s['ui.focus'], Math.round(Math.hypot(s['cursor.fx'] - 174.5, s['cursor.fz'] - 81.5) * 10) / 10];
    await call('input', { op: 'pointer', x: 960, y: 540, active: false }, h.session).catch(() => {});
    await press('select', 4, 20);
    got.select = (await h.state())['ui.focus'];
    await press('start', 4, 20);
    got.paused = (await h.state())['game.playing'];
    got.missing = (await h.state())['cw.three.missing'];
  } finally {
    await h.close();
  }
  return got;
}
let failed = 0;
for (const gpu of gpus) {
  const g = await run(gpu, true);
  const tests = [
    ['play starts', g.playing === 1], ['Play opens the map', g.chart === 4], ['A goes ashore, B comes back', g.ashore[0] >= 1 && g.ashore[1] === 3 && g.again === 4], ['the panel picks a rival and begins', g.panel === 3 && g.picked === 1 && g.begun === 0], ['d-pad moves the cursor', g.dpadMoved > 1], ['the stick moves it', g.stickMoved > 1],
    ['A raises', g.raised > 0], ['B lowers', g.lowered > 0], ['L steps out', g.out === 2], ['R steps in', g.in === 0], ['the cursor stays put', Math.abs(g.zoomed) < 0.01],
    ['Y jumps', g.poiMoved > 0.5], ['X to the bar', g.bar === 1], ['the bar picks a mode', g.mode === 1 && g.item === 7], ['B comes back', g.back === 0],
    ['the level tool', g.levelling === 1 && g.put === 0], ['the flag tool', g.placing === 1], ['A plants the flag and calls them', g.flag === 1 && g.flagMode === 3], ['X goes round: the bar, the small map, the land', g.cycle.join() === '1,2,0'], ['the map cursor starts where the view is', g.mapStart < 0.1], ['the map cursor goes far fast (over 100 tiles in three quarters of a second)', g.mapMoved > 100], ['B comes back from the map', g.mapBack === 0],
    ['a whole jump (X, X, the stick, A) lands where the map cursor was, on the land, in a second and a half', g.jump.focus === 0 && g.jump.off < 1.5 && g.jump.went > 100 && g.jump.frames <= 90], ['the press that jumps shapes nothing', g.jumpShaped[0] === 0 && g.jumpShaped[1] === 0 && g.plainShaped > 0],
    ['a tap on the small map goes there', g.tap[0] === 0 && g.tap[1] < 3], ['select is no second way to the map', g.select === 0],
    ['start pauses', g.paused === 0],
  ];
  for (const [what, ok] of tests) { if (!ok) failed++; if (!ok) console.log(`FAIL ${gpu}: ${what}`); }
  console.log(`${tests.every((t) => t[1]) ? 'ok  ' : 'FAIL'} pad on ${gpu}: ${JSON.stringify(g)}`);
  const c = await run(gpu, false);
  const moved = c.playing === 1 || c.flag === 1 || c.raised > 0;
  console.log(`${moved ? 'FAIL control passed' : 'ok   control fails as it must'} on ${gpu}: ${JSON.stringify(c)}`);
  if (moved) failed++;
}
process.exit(failed ? 1 : 0);
