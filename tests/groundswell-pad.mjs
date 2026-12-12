// Groundswell on the pad alone, on romdev (127.0.0.1:7331), GL and WebGPU: the shipped cart from its title. One
// control at a time, the state read after each: Play opens the campaign's map, A goes ashore and B comes back, X is a single match; the d-pad moves the cursor (and the stick the same way); A
// raises, B lowers; the shoulders step the view out and in; Y jumps to a point of interest; X goes to the bar, the d-pad moves
// along it, A picks a mode, B comes back; the flag tool then A plants the flag; X goes round: the bar, then the map
// (the stick moves its cursor fast, a long way in a second and a half, and A jumps the view there), then the land again;
// select opens the overview map and B closes it; start pauses. CONTROL: the same without the press that starts play; nothing may move.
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
    /* the bar button goes round: the bar, the map, the land; on the map the stick and A jump the view */
    await press('west');
    got.cycle = [(await h.state())['ui.focus']];
    await press('west', 4, 20);
    s = await h.state();
    got.cycle.push(s['ui.focus']);
    const m0 = [s['ui.map_x'], s['ui.map_z']];
    await stick(s['ui.map_x'] > 128 ? -1 : 1, 0, 90);
    s = await h.state();
    got.mapMoved = Math.round(Math.hypot(s['ui.map_x'] - m0[0], s['ui.map_z'] - m0[1]));
    const to = [s['ui.map_x'], s['ui.map_z']];
    await h.shot(join(OUT, `${gpu}-${start ? 'play' : 'control'}-bar-map.png`));
    await press('south', 4, 30);
    s = await h.state();
    got.jumped = [s['ui.focus'], Math.round(Math.hypot(s['cursor.fx'] - to[0], s['cursor.fz'] - to[1]) * 10) / 10];
    for (let i = 0; i < 3; i++) await press('west', 4, 12);
    got.cycle.push((await h.state())['ui.focus']);
    await press('select', 4, 20);
    got.overview = (await h.state())['ui.focus'];
    await h.shot(join(OUT, `${gpu}-${start ? 'play' : 'control'}-map.png`));
    await press('east');
    got.closed = (await h.state())['ui.focus'];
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
    ['the level tool', g.levelling === 1 && g.put === 0], ['the flag tool', g.placing === 1], ['A plants the flag and calls them', g.flag === 1 && g.flagMode === 3], ['X goes round: the bar, the map, the land', g.cycle.join() === '1,2,0'], ['the map cursor goes far fast', g.mapMoved > 60], ['A on the map jumps the view there', g.jumped[0] === 0 && g.jumped[1] < 1.5],
    ['select opens the map', g.overview === 2],
    ['B closes it', g.closed === 0], ['start pauses', g.paused === 0],
  ];
  for (const [what, ok] of tests) { if (!ok) failed++; if (!ok) console.log(`FAIL ${gpu}: ${what}`); }
  console.log(`${tests.every((t) => t[1]) ? 'ok  ' : 'FAIL'} pad on ${gpu}: ${JSON.stringify(g)}`);
  const c = await run(gpu, false);
  const moved = c.playing === 1 || c.flag === 1 || c.raised > 0;
  console.log(`${moved ? 'FAIL control passed' : 'ok   control fails as it must'} on ${gpu}: ${JSON.stringify(c)}`);
  if (moved) failed++;
}
process.exit(failed ? 1 : 0);
