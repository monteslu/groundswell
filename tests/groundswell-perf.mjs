// Groundswell's frame cost, on romdev (a pool timing lane: CW_GPU_KIND=timing; GPU ms in Radeon 890M units when the
// pool gives the lane's scale). Scenes, each measured over FRAMES frames of play:
//   early    the first half minute of a game
//   shaping  a stick held and the land rising and falling all the time (chunks rebuilt, the sea running into a dug pit)
//   crowd    300 walkers at the cursor, the land rising and falling as well
//   late     a world settled for minutes (hundreds of homes and walkers), the view over the busiest part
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

async function measure(h, gpu, what, commands = []) {
  const before = (await h.state())['game.shaped'];
  const r = await call('frame', { op: 'timing', frames: FRAMES, warmup: 30, series: true, commands, maxSeconds: 600 }, h.session, { timeoutMs: 900000 });
  const s = r.series || {};
  const sc = scaleOf(gpu);
  const toRef = (ms) => (sc && sc.b ? Math.max(0, (ms - (sc.a || 0)) / sc.b) : ms);
  const g = (s.gpuMs || s.gpu || []).filter((x) => x != null), c = (s.cpuMs || s.cpu || []).filter((x) => x != null);
  const gr = g.map(toRef);
  console.log(`${gpu.padEnd(6)} ${what.padEnd(9)} GPU ${f2(mean(gr))} ms (p95 ${f2(pct(gr, 0.95))})${sc ? ' in 890M units' : ''}   CPU ${f2(mean(c))} ms (p95 ${f2(pct(c, 0.95))}, worst ${f2(Math.max(...c))})`);
  console.log(`         land points moved while timed: ${(await h.state())['game.shaped'] - before}`);
  return { g, c };
}
for (const gpu of gpus) {
  const h = await openCart('groundswell', { gpu, seed: 1, tag: 'gs-perf', load: gpu === 'webgpu' ? { gpuTiming: true } : {} });
  console.log(`# ${gpu}: ${JSON.stringify(h.loaded?.gpuAdapter?.device || h.gpu)}, lane ${process.env.CW_GPU_TIMING_LANE || 'local'}, scale ${JSON.stringify(scaleOf(gpu))}`);
  try {
    await h.step(200);
    await h.timeline([{ frame: h.frame + 2, buttons: ['south'], until: h.frame + 8 }], h.frame + 30);
    await h.step(300);
    await measure(h, gpu, 'early');
    await h.command('mana 1000');
    await call('input', { op: 'set', ports: [{ south: true, right: true }] }, h.session);
    await measure(h, gpu, 'shaping', ['mana 1000']);
    await call('input', { op: 'set', ports: [{}] }, h.session);
    await h.command('crowd 300');
    await call('input', { op: 'set', ports: [{ east: true, left: true }] }, h.session);
    await measure(h, gpu, 'crowd', ['mana 1000']);
    await call('input', { op: 'set', ports: [{}] }, h.session);
    await h.command('seed 7');
    await h.command('speed 32');
    await h.step(600);
    await h.command('speed 1');
    const st = await h.state();
    console.log(`  late: ${st['game.settlements']} homes, ${st['game.walkers']} walking, rival ${st['game.rival_pop']}; drawn walkers ${st['view.walkers']}, buildings ${st['view.buildings']}, trees ${st['view.trees']}`);
    await measure(h, gpu, 'late');
    console.log(`  missing programs: ${st['cw.three.missing'] ?? '?'}`);
  } finally {
    await h.close();
  }
}
