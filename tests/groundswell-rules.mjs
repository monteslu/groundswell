// Groundswell's rules with no engine and no GPU (groundswell_soak, games/groundswell/src/soak.c), on several seeds:
//   settle   the newcomer bot levels ground round its homes: three minutes in, it has a hall (tier 4) or better and
//            half as many people again as the CONTROL, where nobody shapes
//   alone    nobody shapes: five minutes in, a people has not filled its island (under 700 people)
//   channel  a channel dug two wide and fourteen long from the shore inland: the sea runs up it, ten or more of its
//            tiles wet within a minute. CONTROL: nobody digs, and nothing inland is wet.
//   flag     the rally flag on the island and the rally mode: people stand at the flag and one leads within a minute
//            and a half. CONTROL: no flag.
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
const a = run('--seed', 5, '--seconds', 400, '--rival', 'fair').at(-1), b = run('--seed', 5, '--seconds', 400, '--rival', 'fair').at(-1);
check(a.hash === b.hash, `deterministic: seed 5 twice, hash ${a.hash} and ${b.hash}`);
process.exit(failed ? 1 : 0);
