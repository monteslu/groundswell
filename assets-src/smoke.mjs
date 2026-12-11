// Groundswell's smoke, steam, ash and dust: one billow in sixteen stages of its life, from a tight cauliflower to a
// torn wisp, marched through as a volume of noise under the game's own sun (the view looks one way and the sun stands
// still, so its light can be baked in). Made by this script alone: the game's own.
//   node assets-src/smoke.mjs <out.png>
// 4 x 4 frames, row 0 first. Red: the sun on it. Green: the sky on it. Blue: how thick it is. Alpha: how much it hides.
import { Worker, isMainThread, parentPort, workerData } from 'node:worker_threads';
import { writePng } from '../deps/cartwheel-engine/tools/lib/png.mjs';
const F = 160, N = 4, SUN = norm([0.62, 0.36, 0.69]);
function norm(v) { const l = Math.hypot(...v); return v.map((x) => x / l); }
const hash = (x, y, z) => { let h = Math.imul(x, 73856093) ^ Math.imul(y, 19349663) ^ Math.imul(z, 83492791); h = Math.imul(h ^ (h >>> 16), 0x45d9f3b); h = Math.imul(h ^ (h >>> 16), 0x45d9f3b); return ((h ^ (h >>> 16)) >>> 0) / 4294967296; };
const sm = (t) => t * t * (3 - 2 * t), mix = (a, b, t) => a + (b - a) * t;
function noise(x, y, z) {
  const xi = Math.floor(x), yi = Math.floor(y), zi = Math.floor(z), fx = sm(x - xi), fy = sm(y - yi), fz = sm(z - zi);
  const c = (a, b, d) => hash(xi + a, yi + b, zi + d);
  return mix(mix(mix(c(0, 0, 0), c(1, 0, 0), fx), mix(c(0, 1, 0), c(1, 1, 0), fx), fy), mix(mix(c(0, 0, 1), c(1, 0, 1), fx), mix(c(0, 1, 1), c(1, 1, 1), fx), fy), fz);
}
const billow = (x, y, z) => { // lumps with creases between, each octave turned from the last
  let s = 0, a = 0.62;
  for (let i = 0; i < 4; i++) { const v = noise(x + 11.3 * i, y + 5.7, z); s += a * Math.min(1, Math.abs(v * 2 - 1) * 1.7); a *= 0.52; [x, y, z] = [(x * 0.8 - y * 0.6) * 2.03, (x * 0.48 + y * 0.64 - z * 0.6) * 2.03, (x * 0.36 + y * 0.48 + z * 0.8) * 2.03]; }
  return s;
};
function dens(x, y, z, t) {
  const r = Math.hypot(x, y * (1.05 - 0.12 * t), z);
  if (r > 0.98) return 0;
  const k = 2.3, u = t * 0.9;
  const b = billow(x * k + 3.1, y * k - u * 1.3 + 9.2, z * k + u * 0.6);
  const body = mix(0.50, 0.60, t), d = (body - r) * mix(2.6, 1.5, t) + (b - 0.54) * mix(1.0, 1.25, t) - t * 0.06;
  return Math.max(0, Math.min(1, d * mix(3.2, 1.1, t))) * Math.max(0, Math.min(1, (0.98 - r) * 7));
}
function frame(k) {
  const t = k / 15, out = new Uint8Array(F * F * 4), ST = 44, dz = 2 / ST, SIG = mix(13, 4.2, t);
  for (let py = 0; py < F; py++)
    for (let px = 0; px < F; px++) {
      const x = ((px + 0.5) / F) * 2 - 1, y = 1 - ((py + 0.5) / F) * 2;
      let T = 1, sun = 0, sky = 0, thick = 0;
      if (x * x + y * y < 0.97)
        for (let s = 0; s < ST && T > 0.01; s++) {
          const z = 1 - (s + 0.5) * dz, d = dens(x, y, z, t);
          if (d <= 0.002) continue;
          let o = 0, q = 0;
          for (let l = 1; l <= 7; l++) { const h = l * 0.075; o += dens(x + SUN[0] * h, y + SUN[1] * h, z + SUN[2] * h, t); }
          for (let l = 1; l <= 3; l++) { const h = l * 0.11; q += dens(x, y + h * 0.7, z + h * 0.7, t); }
          const a = 1 - Math.exp(-d * SIG * dz), L = Math.exp(-o * 0.075 * SIG * 0.55), A = Math.exp(-q * 0.11 * SIG * 0.40);
          sun += T * a * (0.75 * L + 0.25 * Math.exp(-o * 0.075 * SIG * 0.15)), sky += T * a * A, thick += d * dz, T *= 1 - a;
        }
      const A = 1 - T, i = (py * F + px) * 4;
      out[i] = A > 0.002 ? Math.min(255, (sun / A) * 255) : 120, out[i + 1] = A > 0.002 ? Math.min(255, (sky / A) * 255) : 160, out[i + 2] = Math.min(255, thick * 255), out[i + 3] = Math.min(255, A * 255);
    }
  return out;
}
if (isMainThread) {
  const S = F * N, sheet = new Uint8Array(S * S * 4);
  let next = 0;
  await Promise.all(Array.from({ length: 8 }, () => new Promise((res) => {
    const w = new Worker(new URL(import.meta.url), { workerData: {} });
    const give = () => { if (next < 16) w.postMessage(next++); else { w.terminate(); res(); } };
    w.on('message', ({ k, px }) => {
      for (let y = 0; y < F; y++) sheet.set(px.subarray(y * F * 4, (y + 1) * F * 4), (((k >> 2) * F + y) * S + (k & 3) * F) * 4);
      give();
    });
    give();
  })));
  writePng(process.argv[2], S, S, sheet);
} else parentPort.on('message', (k) => parentPort.postMessage({ k, px: frame(k) }));
