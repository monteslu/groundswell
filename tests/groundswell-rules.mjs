// Groundswell's rules with no engine and no GPU (groundswell_soak, games/groundswell/src/soak.c), on several seeds:
//   settle   the newcomer bot levels ground round its homes: three minutes in, it has a hall (tier 4) or better and
//            half as many people again as the CONTROL, where nobody shapes
//   alone    nobody shapes: five minutes in, a people has not filled its island (under 700 people)
//   channel  a channel dug two wide and fourteen long from the shore inland: the sea runs up it, ten or more of its
//            tiles wet within a minute. CONTROL: nobody digs, and nothing inland is wet.
//   flag     the rally flag on the island and the rally mode: people stand at the flag and one leads within a minute
//            and a half. CONTROL: no flag.
//   powers   each power's strike, its answer, its price, and the control where nothing is cast
//   no clock the Groundswell comes only when it is called: nobody calls it, and it never comes; the rival calls it itself
//   the same world twice gives the same hash (the rules are deterministic)
//   node tests/groundswell-rules.mjs [--soak <path>]
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const argv = process.argv.slice(2);
const soak = argv.includes('--soak') ? resolve(argv[argv.indexOf('--soak') + 1])
  : [join(ROOT, 'build/native/games/groundswell/groundswell_soak')].find(existsSync);
if (!soak || !existsSync(soak)) { console.error('no groundswell_soak: build it (scripts/build.sh), or --soak <path>'); process.exit(2); }
function run(...args) {
  const r = spawnSync(soak, args.map(String), { encoding: 'utf8', maxBuffer: 1 << 26 });
  if (r.status !== 0) throw new Error(`${args.join(' ')}: exit ${r.status}`);
  return r.stdout.trim().split('\n').map((l) => JSON.parse(l));
}
let failed = 0;
const check = (ok, what) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) failed++; };

for (const seed of [1, 2, 3, 4]) {
  const s = run('--seed', seed, '--seconds', 180), end = s.at(-1), at = s.at(-2);
  const i = run('--seed', seed, '--seconds', 300, '--player', 'idle'), c = i.find((l) => l.t === 180), late = i.find((l) => l.t === 300);
  check(end.max_tier >= 4, `seed ${seed}: the bot grew a home to tier ${end.max_tier} (a hall or better) in 3 minutes`);
  check(at.pop > c.pop * 1.5, `seed ${seed}: ${at.pop} people in 3 minutes, against ${c.pop} with nobody shaping (the control)`);
  check(late.pop < 700, `seed ${seed}: with nobody shaping, ${late.pop} people in 5 minutes`);
  const ch = run('--seed', seed, '--scenario', 'channel', '--seconds', 60).at(-2);
  check(ch.channel_wet >= 10, `seed ${seed}: the sea ran up the dug channel (${ch.channel_wet} of 14 tiles wet)`);
  const cc = run('--seed', seed, '--scenario', 'channel', '--seconds', 60, '--player', 'idle').at(-2);
  check(cc.channel_wet < 4, `seed ${seed}, control (no channel dug): ${cc.channel_wet} of 14 tiles wet`);
  const fl = run('--seed', seed, '--scenario', 'flag', '--seconds', 90).at(-2);
  check(fl.at_flag > 0 && fl.leader === 1, `seed ${seed}: people came to the rally flag (${fl.at_flag} there, a leader)`);
  const fc = run('--seed', seed, '--seconds', 90, '--player', 'idle').at(-2);
  check(fc.at_flag === 0 && fc.leader === 0, `seed ${seed}, control (no flag): nobody at a flag, no leader`);
}
// the powers: both gods play eight and a half minutes, then the player's casts one on the rival's most crowded ground and
// no hand moves again (soak.c). CONTROL, every time: the same world with nothing cast, where it must not happen
const power = (p, seed, secs, ...more) => { const l = run('--scenario', p, '--seed', seed, '--rival', 'fair', '--at', 510, '--seconds', 511 + secs, '--every', 1, ...more); return { cast: l.find((x) => 'cast' in x), w: l.filter((x) => 'sea' in x) }; };
for (const seed of [2, 3]) {
  const P = (p, secs, ...more) => power(p, seed, secs, ...more);
  const none = P('quake', 60, '--answer', 'none').w, n0 = none[0], n1 = none.at(-1);
  const q = P('quake', 20), q1 = q.w.at(-1), fewest = (w) => Math.min(...w.slice(0, 10).map((x) => x.near_homes[1]));
  check(q.cast.cast > 0 && q.cast.mana === 850, `seed ${seed}: a landbreak is paid for (mana 1000 to ${q.cast.mana})`);
  check(fewest(q.w) <= q.w[0].near_homes[1] - 2, `seed ${seed}: the landbreak brought homes down (${q.w[0].near_homes[1]} to ${fewest(q.w)})`);
  check(fewest(none) > q.w[0].near_homes[1] - 2, `seed ${seed}, control (nothing cast): they stand (${fewest(none)})`);
  check(q1.slope_bad === 0, `seed ${seed}: the broken land keeps the slope rule`);
  const poor = P('quake', 20, '--answer', 'poor');
  check(poor.cast.cast === -1 && poor.w.at(-1).near_homes[1] === none[20].near_homes[1], `seed ${seed}, control (one mana short): refused, nothing falls`);
  const m = P('mire', 40).w, m1 = m.at(-1), sw = (x) => x.swallowed - n0.swallowed, md = P('mire', 40, '--answer', 'drain').w.at(-1);
  check(sw(m1) > 0 && m1.mire > 20, `seed ${seed}: the mire lies (${m1.mire} tiles) and swallows people (${sw(m1)})`);
  check(md.mire < m1.mire / 5 && md.swallowed < m1.swallowed, `seed ${seed}: drained, it swallows fewer (${md.swallowed})`);
  check(n1.swallowed === n0.swallowed, `seed ${seed}, control (nothing cast): nobody is swallowed`);
  const hr = P('hero', 120).w, hb = hr.at(-1).burned;
  check(Math.max(...hr.map((x) => x.hero)) > 20 && hb > 0, `seed ${seed}: the champion sets out and burns homes (${hb})`);
  const hg = P('hero', 120, '--answer', 'bog').w.at(-1);
  check(hg.burned - hr[0].burned <= (hb - hr[0].burned) / 2 && hg.hero === -1, `seed ${seed}: bogged in the road, it burns half as many or fewer, and falls (${hg.burned} against ${hb})`);
  check(none.at(30).burned - n0.burned < hb - hr[0].burned && n1.hero === -1, `seed ${seed}, control (nothing cast): no champion of the player's, and no home burned by one`);
  const f = P('mount', 60).w, f1 = f.at(-1), fw = P('mount', 60, '--answer', 'wall').w.at(-1), lava = Math.max(...f.map((x) => x.lava));
  check(f1.top >= f[0].top && lava > 60 && f1.rock > 80 && f1.slope_bad === 0, `seed ${seed}: the firemount pours (${lava} tiles of lava, ${f1.rock} of rock)`);
  check(f1.near_homes[1] <= f[0].near_homes[1] - 3, `seed ${seed}: and takes homes (${f[0].near_homes[1]} to ${f1.near_homes[1]})`);
  check(fw.beyond < f1.beyond * 0.6, `seed ${seed}: ground raised in its way holds it (${f1.beyond} tiles of rock far out, ${fw.beyond} with the ring)`);
  check(n1.rock <= n0.rock, `seed ${seed}, control (nothing cast): no more rock`);
  const t = P('tide', 60).w, wet = Math.max(...t.map((x) => x.land_wet)), low = Math.min(...t.map((x) => x.low[1])), up = P('tide', 60, '--answer', 'up').w;
  check(wet > 1500 && low <= t[0].low[1] * 0.3, `seed ${seed}: the tide covers the low land (${wet} tiles) and takes low homes (${t[0].low[1]} to ${low})`);
  check(t.at(-1).sea === 0.5 && t.at(-1).land_wet < 40, `seed ${seed}: and drains away (${t.at(-1).land_wet} tiles still wet)`);
  const lost = (w) => w[0].homes[1] - Math.min(...w.slice(0, 30).map((x) => x.homes[1]));
  check(lost(up) < lost(t) * 0.5, `seed ${seed}: homes stood a step up before it stay dry (${lost(up)} lost, against ${lost(t)})`);
  check(t.at(-1).rubble > none.at(-1).rubble + 20, `seed ${seed}: and leaves wreckage on their fields (${t.at(-1).rubble} tiles of it, ${none.at(-1).rubble} without)`);
  check(Math.max(...none.map((x) => x.land_wet)) < 200, `seed ${seed}, control (nothing cast): the low land is dry`);
  const c = P('call', 8).w.at(-1);
  check(c.left > 40 && c.left <= 60 && c.phase === 1 && n1.left === 0 && n1.phase === 0, `seed ${seed}: called, the Groundswell is ${c.left} seconds off (phase ${c.phase}); not called, no countdown (${n1.left}, phase ${n1.phase})`);
}
// no clock: with nobody to call it, the hill never rises (twenty-five minutes; the old clock brought it at sixteen).
// And the rival calls it itself: a fierce one, against nobody, before twenty minutes are out
const still = run('--seed', 2, '--seconds', 1500, '--every', 60, '--player', 'idle'), quiet = still.filter((l) => 'phase' in l && !l.end);
check(quiet.length >= 24 && quiet.every((l) => l.phase === 0) && still.at(-1).caller === -1, `nobody calls it: no Groundswell in ${quiet.length} minutes (phases ${[...new Set(quiet.map((l) => l.phase))].join(",")})`);
const fierce = run('--seed', 2, '--seconds', 1500, '--every', 1500, '--player', 'idle', '--rival', 'fierce').at(-1);
check(fierce.caller === 1 && fierce.called > 0 && fierce.called < 1200 && fierce.over === 1, `the fierce rival calls it itself, at ${fierce.called} seconds, and the match ends (${fierce.seconds})`);
check(run('--scenario', 'quake', '--seed', 2, '--rival', 'fair', '--at', 5, '--seconds', 7).find((x) => 'cast' in x).cast === -5, 'a people with hardly a home is not struck');
check(run('--scenario', 'hero', '--seed', 2, '--rival', 'fair', '--at', 200, '--seconds', 202).find((x) => 'cast' in x).cast === -6, 'no champion where there is no dry way');
// a home that fell can be made level again: the rival's landbreak on the player's homes while the player's people are
// away at war, and fifteen seconds on the player's god still reaches every ground a home fell on (two minutes: GS_FELL_S).
// CONTROL: without that rule (--fell 0) some of them are out of its reach, as nobody stands by them
const struck = (...more) => run('--scenario', 'quake', '--struck', 1, '--seed', 3, '--rival', 'fair', '--at', 510, '--seconds', 526, '--every', 1, ...more).filter((x) => 'fallen' in x).at(-1);
const fell = struck(), gone = struck('--fell', 0);
check(fell.fallen >= 3 && fell.fallen_reach === fell.fallen, `homes struck down while their people are away: the ground of all ${fell.fallen} can be made level again (${fell.fallen_reach} in reach)`);
check(gone.fallen === fell.fallen && gone.fallen_reach < gone.fallen, `control (a fallen home gives no reach): ${gone.fallen_reach} of ${gone.fallen} in reach`);
const a = run('--seed', 5, '--seconds', 400, '--rival', 'fair').at(-1), b = run('--seed', 5, '--seconds', 400, '--rival', 'fair').at(-1);
check(a.hash === b.hash, `deterministic: seed 5 twice, hash ${a.hash} and ${b.hash}`);
process.exit(failed ? 1 : 0);
