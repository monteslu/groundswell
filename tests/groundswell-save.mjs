// The campaign's save, for real, on romdev: a new cart (a copy of it at a path of its own, so no save is there) opens at
// world 1; world 1 is played through its panel and won, and the map stands at world 2; the cart is shut down (its
// memory gone) and loaded again: the map still stands at world 2 and goes ashore on it. CONTROLS: a match begun and
// lost, or left, saves no win: after a power off in the middle of world 2 the map is at world 2 still; and a fresh copy
// is at world 1.
//   node tests/groundswell-save.mjs [--gpu gl|webgpu]
import { copyFileSync, mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { ROOT, cartPath } from './lib/romdev.mjs';
const gpu = process.argv.includes('--gpu') ? process.argv[process.argv.indexOf('--gpu') + 1] : 'webgpu';
const from = cartPath('groundswell'), DIR = join(ROOT, 'out/save', String(process.pid)), FRESH = join(ROOT, 'out/save', `${process.pid}-fresh`);
for (const d of [DIR, FRESH]) mkdirSync(d, { recursive: true }), copyFileSync(from, join(d, 'groundswell.wasc'));
let failed = 0;
const check = (ok, what) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) failed++; };
async function power(dir, fn) {
  process.env.GROUNDSWELL_CART_DIR = dir;
  const { openCart } = await import('./lib/romdev.mjs');
  const h = await openCart('groundswell', { gpu, seed: null, tag: 'gs-save' }) /* (a seeded run starts with no save, whatever there was: the engine clears it) */;
  const press = async (b, after) => { const f = h.frame + 2; await h.timeline([{ frame: f, buttons: [b], until: f + 4 }], f + 4 + after); };
  const at = async () => { const s = await h.state(); return { world: s['campaign.world'], at: s['campaign.at'], focus: s['ui.focus'] }; };
  try { await h.step(200); await press('south', 60); return await fn(h, press, at); } finally { await h.close(); }
}
try {
  await power(DIR, async (h, press, at) => {
    const a = await at();
    check(a.focus === 4 && a.at === 1, `a new cart opens its map at world 1 (${JSON.stringify(a)})`);
    await press('right', 30);
    check((await at()).at === 1, 'a world not yet open cannot be picked');
    await press('south', 90), await press('south', 30);
    const b = await at();
    check(b.world === 1 && b.focus === 0, `A goes ashore and begins (${JSON.stringify(b)})`);
    await h.command('fate 0');
    await h.step(1500);
    check((await at()).focus === 3, 'the match is won, and its panel shows');
    await press('south', 120);
    const c = await at();
    check(c.focus === 4 && c.at === 2, `the map stands at world 2 (${JSON.stringify(c)})`);
  });
  await power(DIR, async (h, press, at) => {
    const a = await at();
    check(a.focus === 4 && a.at === 2, `after a power off it stands at world 2 still (${JSON.stringify(a)})`);
    await press('south', 90), await press('south', 60);
    check((await at()).world === 2, 'and goes ashore there');
    await h.command('fate 1');
    await h.step(1500);
    check((await h.state())['game.winner'] === 1, 'world 2 is lost');
    await press('south', 90);
    const b = await at();
    check(b.world === 2 && b.focus === 3, `A tries it again at once (${JSON.stringify(b)})`);
  });
  await power(DIR, async (h, press, at) => { const a = await at(); check(a.at === 2, `a loss opens nothing and costs nothing (${JSON.stringify(a)})`); });
  await power(FRESH, async (h, press, at) => { const a = await at(); check(a.at === 1, `control: a fresh cart is at world 1 (${JSON.stringify(a)})`); });
} finally { for (const d of [DIR, FRESH]) rmSync(d, { recursive: true, force: true }); }
process.exit(failed ? 1 : 0);
