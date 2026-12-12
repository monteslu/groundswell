// Groundswell's frame cost, on romdev (a pool timing lane: CW_GPU_KIND=timing; GPU ms in Radeon 890M units when the
// pool gives the lane's scale). Scenes, each measured over FRAMES frames of play:
//   showcase   a town by the shore, its people out, with the miniature blur; no blur: without it
//   early      the first seconds of a game
//   shore      the shore raised and lowered without pause, as fast as a held button does (chunks rebuilt, the sea moving)
//   late       twelve and a half minutes into a match: hundreds of homes and walkers on both sides
//   late+land  the same with the land raised and lowered without pause under it
//   rising, clash  the Groundswell heaving up the middle of the world; the last battle on it
//   landbreak, mire, firemount, tide   each power struck on the showcase's town, timed through the whole of it (--powers: these alone)
//   gather, fight   the mode changed as the timing starts: every walker plans a new way
//   --worlds    only the campaign's: its map, and one world of each look late in its match, wide
//   --clash     only the last battle, two hosts of 65 bands meeting on the hill
//   --woods     only a wood on every tile, at the three zooms
//   --parts [--partlist a,b]   the late wide view with a part of the picture off, each in turn
//   --minimap   only what the small map costs: a town from the normal view and a full world from the wide one, each timed
//               without it and with it, turn about, four times (the part command), and the last battle the same
//   --passes    on WebGPU, each render pass's GPU ms under every scene (the engine's own timers, its 16-frame means)
//   node tests/groundswell-perf.mjs [--gpu gl|webgpu|both] [--frames n]
import { openCart, call } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
const arg = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const FRAMES = +arg('--frames', 240);
const gpus = { gl: ['gl'], webgpu: ['webgpu'], both: ['webgpu', 'gl'] }[arg('--gpu', 'both')];
function scaleOf(gpu) {
  const v = process.env[`CW_GPU_TIMING_SCALE_${gpu === 'webgpu' ? 'WEBGPU' : 'GL'}`];
  if (!v) return null;
  try { const j = JSON.parse(v); return typeof j === 'number' ? { a: 0, b: 1 / j } : j; } catch { return null; }
}
const mean = (a) => (a.length ? a.reduce((p, q) => p + q, 0) / a.length : NaN);
const pct = (a, q) => { const s = [...a].sort((x, y) => x - y); return s.length ? s[Math.min(s.length - 1, Math.floor(s.length * q))] : NaN; };
const f2 = (x) => (Number.isFinite(x) ? x.toFixed(2) : '-');

async function measure(h, gpu, what, commands = [], frames = FRAMES) {
  const before = (await h.state())['game.shaped'];
  const n = what === 'rising' ? 1200 : frames, passes = gpu === 'webgpu' && argv.includes('--passes');
  const r = await call('frame', { op: 'timing', frames: n, warmup: 30, series: true, commands, maxSeconds: 600, ...(passes ? { passTimers: true, window: n } : {}) }, h.session, { timeoutMs: 900000 });
  const s = r.series || {};
  const sc = scaleOf(gpu);
  const toRef = (ms) => (sc && sc.b ? Math.max(0, (ms - (sc.a || 0)) / sc.b) : ms);
  const g = (s.gpuMs || s.gpu || []).filter((x) => x != null), c = (s.cpuMs || s.cpu || []).filter((x) => x != null);
  const gr = g.map(toRef);
  console.log(`${gpu.padEnd(6)} ${what.padEnd(9)} GPU ${f2(mean(g))} ms (p95 ${f2(pct(g, 0.95))}, worst ${f2(Math.max(...g))}) on this card${sc ? `, ${f2(mean(gr))} (p95 ${f2(pct(gr, 0.95))}, worst ${f2(Math.max(...gr))}) in 890M units` : ''}   CPU ${f2(mean(c))} ms (p95 ${f2(pct(c, 0.95))}, worst ${f2(Math.max(...c))})`);
  const odd = (a) => { const m = pct(a, 0.5), o = a.map((v, i) => [i, v]).filter(([, v]) => v > Math.max(1.5 * m, m + 1)); return o.length ? `${o.length}: ${o.slice(0, 8).map(([i, v]) => `${f2(v)} ms at ${i}`).join(', ')}` : 'none'; };
  console.log(`         frames well over the rest: GPU ${odd(g)}; CPU ${odd(c)}`);
  const pt = passes && r.windows?.at(-1)?.passTimers;
  if (pt) console.log(`         passes (${f2(pt.totalGpuMs)} ms in all): ${Object.entries(pt.passes || {}).filter(([, v]) => v.gpuMs > 0.005).sort((a, b) => b[1].gpuMs - a[1].gpuMs).map(([k, v]) => `${k} ${f2(v.gpuMs)}`).join(', ')}`);
  console.log(`         land points moved while timed: ${(await h.state())['game.shaped'] - before}`);
  return { g, c };
}
for (const gpu of gpus) {
  const h = await openCart('groundswell', { gpu, seed: 1, tag: 'gs-perf', load: gpu === 'webgpu' ? { gpuTiming: true } : {} });
  console.log(`# ${gpu}: ${JSON.stringify(h.loaded?.gpuAdapter?.device || h.gpu)}, lane ${process.env.CW_GPU_TIMING_LANE || 'local'}, scale ${JSON.stringify(scaleOf(gpu))}`);
  try {
    await h.step(200);
    await h.timeline([{ frame: h.frame + 2, buttons: ['south'], until: h.frame + 8 }, { frame: h.frame + 40, buttons: ['west'], until: h.frame + 44 }, { frame: h.frame + 100, buttons: ['south'], until: h.frame + 104 }], h.frame + 140);
    await h.step(300);
    await h.command('showcase');
    await h.step(300);
    if (argv.includes('--worlds')) {
      await h.command('seed 2'); // (a single match's late wide view, to set them against)
      await h.command('rival 1');
      for (let i = 0; i < 5; i++) await h.command('warp 150');
      await h.command('step 2');
      await h.step(150);
      await measure(h, gpu, 'late wide');
      await h.command('chart 12');
      await h.step(200);
      await measure(h, gpu, 'map');
      for (const w of (arg('--only', '3,7,8,9,10,11,12,14')).split(',')) {
        await h.command(`world ${w}`);
        await h.command('calls 0'); /* (late in its match, not its last battle) */
        for (let i = 0; i < 4; i++) await h.command('warp 150');
        await h.command('step 2');
        await h.step(150);
        const s = await h.state();
        console.log(`  world ${w}: ${s['game.settlements']} homes, ${s['game.walkers']} walking, rival ${s['game.rival_pop']}, ${s['view.trees']} things grow`);
        await measure(h, gpu, `world ${w}`);
      }
      continue;
    }
    if (argv.includes('--minimap')) {
      const pair = async (name) => {
        const off = [], on = [];
        for (let r = 0; r < 4; r++)
          for (const side of r % 2 ? [1, 0] : [0, 1]) {
            await h.command(`part minimap ${side}`);
            await h.step(40);
            (side ? on : off).push(mean((await measure(h, gpu, `${name} ${side ? 'map' : 'no map'}`)).g));
          }
        const sc = scaleOf(gpu), toRef = (ms) => (sc && sc.b ? Math.max(0, (ms - (sc.a || 0)) / sc.b) : ms);
        console.log(`MINIMAP ${gpu} ${name}: without ${f2(mean(off))} ms, with ${f2(mean(on))} ms, the small map costs ${(mean(on) - mean(off)).toFixed(3)} ms on this card (rounds: ${on.map((v, i) => (v - off[i]).toFixed(3)).join(', ')})${sc ? `; in 890M units without ${f2(toRef(mean(off)))}, with ${f2(toRef(mean(on)))}` : ''}`);
      };
      await pair('town');
      for (const c of ['seed 2', 'rival 1', 'calls 0', 'warp 150', 'warp 150', 'warp 150', 'warp 150', 'warp 150', 'step 2']) await h.command(c);
      await h.step(150);
      await pair('late wide');
      for (const c of ['step 1', 'seed 2', 'clash 65 65 20']) await h.command(c);
      await h.step(420);
      await pair('clash');
      continue;
    }
    if (argv.includes('--woods')) { // a wood on every tile, at the three zooms
      await h.command('seed 2');
      await h.command('goto 64 150');
      await h.command('woods 1');
      for (const [z, n] of [[0, 'woods close'], [1, 'woods'], [2, 'woods wide']]) { await h.command(`step ${z}`); await h.step(150); console.log(`  ${(await h.state())['view.trees']} things grow`); await measure(h, gpu, n); }
      continue;
    }
    if (argv.includes('--clash')) { // the last battle at its thickest, at the three zooms, and the town close up
      await h.command('step 0'), await h.step(120), await measure(h, gpu, 'close');
      await h.command('seed 2'), await h.command('clash 65 65 20');
      await h.step(420);
      for (const [z, n] of [[1, 'clash'], [0, 'clash close'], [2, 'clash wide']]) { await h.command(`step ${z}`); await h.step(100); await measure(h, gpu, n); }
      console.log(`  missing programs: ${(await h.state())['cw.three.missing'] ?? '?'}`);
      continue;
    }
    if (argv.includes('--powers')) {
      for (const [p, name, wait, n] of [[0, 'landbreak', 150, 300], [1, 'mire', 200, 240], [3, 'firemount', 240, 480], [3, 'lava', 900, 480], [4, 'tide', 470, 420], [2, 'champion', 60, 300], [5, 'call', 3580, 600]]) {
        await h.command('showcase');
        await h.step(240);
        if (p === 5) { // a match far enough on, and the hill as it rises
          for (const c of ['seed 2', 'rival 1', 'warp 150', 'warp 150', 'warp 120', 'goto 128 128']) await h.command(c);
          console.log('  the Call:', JSON.stringify(await h.command('power 5 128 128 0')));
        } else await h.command(p === 2 ? 'hero -1.5 1.5' : `power ${p} 66 130 1`);
        await h.step(wait);
        await measure(h, gpu, name, [], n);
      }
      console.log(`  missing programs: ${(await h.state())['cw.three.missing'] ?? '?'}`);
      continue;
    }
    if (!argv.includes('--parts')) {
    await measure(h, gpu, 'showcase');
    for (const [z, n] of [[0, 'close'], [2, 'wide']]) { await h.command(`step ${z}`); await h.step(120); await measure(h, gpu, n); }
    await h.command("step 1");
    await h.step(90);
    await h.command('mini 0');
    await measure(h, gpu, 'no blur');
    await h.command('mini 1');
    await measure(h, gpu, 'early');
    await h.command('goto 12 64');
    await h.command('churn 1');
    await h.step(60);
    await measure(h, gpu, 'shore');
    await h.command('churn 0');
    }
    await h.command('seed 2');
    await h.command('rival 1');
    await h.command('calls 0'); /* (nobody calls the last battle while the late match is warped on: it stays a match) */
    for (let i = 0; i < 5; i++) await h.command('warp 150');
    const st = await h.state();
    console.log(`  late: ${st['game.settlements']} homes, ${st['game.walkers']} walking, rival ${st['game.rival_pop']}`);
    await h.step(120);
    await measure(h, gpu, 'late');
    for (const [z, n] of [[0, 'late close'], [2, 'late wide']]) { await h.command(`step ${z}`); await h.step(120); await measure(h, gpu, n); }
    if (argv.includes('--parts')) {
      await measure(h, gpu, 'late wide');
      for (const [p, off] of arg('--partlist', 'prepass,ssao,trees,bushes,grass,leafshade,homes,mini,people,shadow,land,water').split(',').filter(Boolean).map((q) => [q, 0])) {
        const c = (v) => (p === 'mini' ? `mini ${v}` : `part ${p} ${v}`);
        await h.command(c(off));
        await h.step(20);
        await measure(h, gpu, `${off ? 'with' : 'no'} ${p}`);
        const now = await h.state();
        if (now['cw.three.missing'] > 0) console.log(`  missing: not a fair reading: ${now['cw.three.missing']} draw states were skipped`);
        await h.command(c(1 - off));
        await h.step(20);
      }
      continue;
    }
    await h.command('step 1');
    await h.step(60);
    await h.command('churn 1');
    await h.step(60);
    await measure(h, gpu, 'late+land');
    await h.command('churn 0');
    for (const m of [1, 2]) {
      await h.command(`mode ${m}`);
      await measure(h, gpu, m === 1 ? 'gather' : 'fight');
    }
    /* the Call, and a minute on the hill rises (there is no clock: it comes no other way) */
    await h.command('calls 1');
    console.log('  the Call:', JSON.stringify(await h.command('power 5 128 128 0')));
    await h.command('warp 64');
    await h.command('goto 128 128');
    await h.step(30);
    console.log('  phase (2: rising):', (await h.state())['game.phase']);
    await measure(h, gpu, 'rising');
    await h.command('warp 40');
    for (let i = 0; i < 12 && (await h.state())['game.phase'] < 3; i++) await h.step(100); /* (to the muster: the battle itself is what is timed) */
    await h.step(120);
    console.log('  phase (3: the last battle):', (await h.state())['game.phase']);
    await measure(h, gpu, 'clash');
    console.log(`  missing programs: ${(await h.state())['cw.three.missing'] ?? '?'}`);
  } finally {
    await h.close();
  }
}
