// No grid in the sea: the open sea on romdev, at the three zooms, at the four corners (half of each look is the sea past the world)
// and at three moments, the picture laid back on the water's own plane and correlated with itself. A pattern that
// repeats (a checker, a tile, a lattice) grows alike again at the same step in every look; waves that have no grid to
// them only grow less alike. CONTROL: a checker of 12 levels painted over the same
// pictures must fail.   node tests/groundswell-sea.mjs [--gpu gl|webgpu] [--keep <dir>]
import { spawnSync } from 'node:child_process';
import { mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { openCart, ROOT } from './lib/romdev.mjs';
const opt = (k, d) => (process.argv.includes(k) ? process.argv[process.argv.indexOf(k) + 1] : d);
const gpu = opt('--gpu', 'webgpu'), keep = opt('--keep', ''), dir = keep || join(ROOT, 'out/sea');
const LIMIT = 0.20;
mkdirSync(dir, { recursive: true });
const PITCH = 0.82, DIST = 48.5, TH = Math.tan((18 * Math.PI) / 360);
/* the picture as luminance on the water's plane: N x M samples step metres apart, across the view and up it */
function lay(file, Z, grid) {
  const r = spawnSync('convert', [file, '-resize', '1920x1080!', '-colorspace', 'Gray', '-depth', '8', 'gray:-'], { maxBuffer: 1 << 26 });
  const px = r.stdout, { N, M, step } = grid, out = new Float64Array(N * M), d = DIST * Z, c = Math.cos(PITCH), s = Math.sin(PITCH);
  for (let j = 0; j < M; j++)
    for (let i = 0; i < N; i++) {
      const u = (i - (N - 1) / 2) * step, v = (j - (M - 1) / 2) * step; // v: away from the eye
      const depth = d + v * c, sx = 960 + (u / (depth * TH * (16 / 9))) * 960, sy = 540 - ((v * s) / (depth * TH)) * 540;
      const x = Math.max(0, Math.min(1918, sx)), y = Math.max(0, Math.min(1078, sy)), ix = x | 0, iy = y | 0, fx = x - ix, fy = y - iy, p = (a, b) => px[b * 1920 + a];
      out[j * N + i] = p(ix, iy) * (1 - fx) * (1 - fy) + p(ix + 1, iy) * fx * (1 - fy) + p(ix, iy + 1) * (1 - fx) * fy + p(ix + 1, iy + 1) * fx * fy;
    }
  return out;
}
const blur = (a, N, M, R) => { // a box blur, twice, its edges short
  let src = a;
  for (let pass = 0; pass < 2; pass++)
    for (const [n, m, at] of [[N, M, (k, l) => l * N + k], [M, N, (k, l) => k * N + l]]) {
      const dst = new Float64Array(N * M);
      for (let l = 0; l < m; l++) {
        const sum = [0];
        for (let k = 0; k < n; k++) sum.push(sum[k] + src[at(k, l)]);
        for (let k = 0; k < n; k++) { const lo = Math.max(0, k - R), hi = Math.min(n - 1, k + R); dst[at(k, l)] = (sum[hi + 1] - sum[lo]) / (hi - lo + 1); }
      }
      src = dst;
    }
  return src;
};
/* the picture less its broad colour and its finest glints, against itself at every step */
function selfLike(a, { N, M }) {
  const broad = blur(a, N, M, Math.round(N / 5)), soft = blur(a, N, M, 1), x = soft.map((v, i) => v - broad[i]);
  let mean = 0; for (const v of x) mean += v; mean /= x.length;
  let e = 0; for (let i = 0; i < x.length; i++) x[i] = Math.max(-3e9, x[i] - mean), e += x[i] * x[i];
  e /= x.length;
  const LX = Math.floor(N * 0.4), LY = Math.floor(M * 0.4), out = [];
  for (let dy = 0; dy <= LY; dy++)
    for (let dx = -LX; dx <= LX; dx++) {
      if (!dy && dx < 0) continue;
      let s = 0, n = 0;
      for (let j = 0; j + dy < M; j++) for (let i = Math.max(0, -dx); i < N && i + dx < N; i++) s += x[j * N + i] * x[(j + dy) * N + i + dx], n++;
      out.push([dx, dy, s / n / e]);
    }
  return { corr: out, sd: Math.sqrt(e) };
}
const ZOOMS = [['close', 0, 0.28], ['normal', 1, 1], ['wide', 2, 1.8]];
const paint = (a, g) => a.map((v, i) => v + 6 * Math.sign(Math.sin(((i % g.N) * g.step) / (0.9 * g.Z)) * Math.sin((Math.floor(i / g.N) * g.step) / (0.9 * g.Z))));
let failed = 0;
const h = await openCart('groundswell', { gpu, seed: 1, tag: 'gs-sea' });
try {
  await h.command('env GROUNDSWELL_NO_HUD=1');
  await h.step(200);
  await h.timeline([{ frame: h.frame + 2, buttons: ['south'], until: h.frame + 8 }, { frame: h.frame + 40, buttons: ['west'], until: h.frame + 44 }, { frame: h.frame + 100, buttons: ['south'], until: h.frame + 104 }], h.frame + 140);
  await h.command('mini 0');
  for (const [name, stepN, Z] of ZOOMS) {
    await h.command(`step ${stepN}`);
    const grid = { N: 130, M: 92, step: (2 * DIST * Z * TH * (16 / 9) * 0.88) / 130, Z };
    grid.M = Math.floor((2 * DIST * Z * TH * 0.80) / Math.sin(PITCH) / grid.step);
    const sums = { real: null, control: null };
    let sd = 0, n = 0;
    for (const [x, z] of [[8, 248], [248, 8], [8, 8], [248, 248]]) {
      await h.command(`goto ${x} ${z}`);
      await h.step(150);
      const files = [0, 1, 2].map((k) => join(dir, `${name}-${x}-${k}.png`));
      await h.looks(420, files.map((shot, k) => ({ frame: 130 * (k + 1), shot })));
      for (const f of files) {
        const a = lay(f, Z, grid);
        for (const [k, img] of [['real', a], ['control', paint(a, grid)]]) {
          const r = selfLike(img, grid);
          if (k === 'real') sd += r.sd, n++;
          sums[k] = sums[k] ? sums[k].map((v, i) => v + r.corr[i][2]) : r.corr.map((v) => v[2]);
          sums.at = r.corr;
        }
      }
    }
    /* how far it comes back: a step's likeness over the least on the straight way out to it (waves with no grid to them
     * only ever grow less alike) */
    const score = (k) => {
      const at = new Map(sums.at.map(([dx, dy], i) => [dy * 1000 + dx, sums[k][i] / n]));
      let best = [0, 0, 0];
      for (const [dx, dy] of sums.at) {
        const m = Math.hypot(dx, dy), v = at.get(dy * 1000 + dx);
        if (m * grid.step < 1.5 * Z) continue;
        let low = v;
        for (let q = 1; q < m; q++) low = Math.min(low, at.get(Math.round((dy * q) / m) * 1000 + Math.round((dx * q) / m)) ?? low);
        if (v - low > best[0]) best = [v - low, dx * grid.step, dy * grid.step];
      }
      return best;
    };
    const s = score('real'), c = score('control'), bad = s[0] > LIMIT;
    console.log(`${bad ? 'FAIL' : 'ok  '} ${name}: comes back ${s[0].toFixed(2)} at ${s[1].toFixed(1)} m across, ${s[2].toFixed(1)} m up (limit ${LIMIT}); contrast ${(sd / n).toFixed(1)} levels`);
    console.log(`${c[0] > LIMIT ? 'ok   control fails as it must' : 'FAIL control passed'}: comes back ${c[0].toFixed(2)}`);
    failed += bad + (c[0] <= LIMIT);
  }
} finally { await h.close(); }
if (!keep) rmSync(dir, { recursive: true, force: true });
process.exit(failed ? 1 : 0);
