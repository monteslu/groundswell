// Every world of the campaign played whole, with no engine and no GPU (groundswell_soak --world n): the newcomer bot (the
// hints on the screen and nothing else, at a person's pace) against the world's own rival, over several tries. Every match
// ends, within 5 to 18 minutes; every world is won at least once in its tries, and worlds 1 to 3 nearly always.
// CONTROLS: a player who does nothing wins none of them; in a world that brings a power, with --needs, the same player
// without that power wins a good deal less (by a quarter of the tries at least). --ends: only that every match ends in its time (CI: one try a world). The table is the report.
//   node tests/groundswell-campaign.mjs [--soak <path>] [--seeds n] [--worlds 1,2,3] [--needs] [--ends]
import { spawn } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { availableParallelism } from 'node:os';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const arg = (k, d) => (process.argv.includes(k) ? process.argv[process.argv.indexOf(k) + 1] : d);
const soak = resolve(arg('--soak', join(ROOT, 'build/native/games/groundswell/groundswell_soak')));
if (!existsSync(soak)) { console.error('no groundswell_soak: build it (scripts/build.sh), or --soak <path>'); process.exit(2); }
const SEEDS = +arg('--seeds', 4), FROM = +arg('--from', 0), PLAYER = arg('--player', 'newcomer');
const run = (args) => new Promise((res, rej) => {
  const p = spawn(soak, args.map(String));
  let out = '', last = '';
  p.stdout.on('data', (d) => { out = (out + d).slice(-4000); });
  p.on('close', (c) => { last = out.trim().split('\n').at(-1); c ? rej(new Error(`${args.join(' ')}: exit ${c}`)) : res(JSON.parse(last)); });
});
const names = (await new Promise((res) => { const p = spawn(soak, ['--names', '1']); let o = ''; p.stdout.on('data', (d) => { o += d; }); p.on('close', () => res(o)); })).trim().split('\n').map((l) => JSON.parse(l));
const worlds = arg('--worlds', names.map((_, i) => i + 1).join(',')).split(',').map((n) => +n - 1);
const jobs = [];
for (const w of worlds) {
  for (let s = 1; s <= SEEDS; s++) jobs.push({ w, kind: 'play', args: ['--world', w, '--seed', FROM + s, '--player', PLAYER] });
  if (!process.argv.includes('--no-idle')) for (let s = 1; s <= 2; s++) jobs.push({ w, kind: 'idle', args: ['--world', w, '--seed', FROM + s, '--player', 'idle'] });
  if (process.argv.includes('--needs') && names[w].brings >= 0) for (let s = 1; s <= SEEDS; s++) jobs.push({ w, kind: 'without', args: ['--world', w, '--seed', FROM + s, '--player', PLAYER, '--powers', names[w].powers & ~(1 << names[w].brings)] });
}
let next = 0;
await Promise.all(Array.from({ length: Math.max(1, Math.min(+arg('--jobs', 8), availableParallelism() - 2)) }, async () => {
  while (next < jobs.length) { const j = jobs[next++]; j.r = await run([...j.args, '--seconds', 2400, '--every', 2400]); }
}));
let failed = 0;
const bad = [];
const mmss = (s) => `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;
for (const w of worlds) {
  const of = (k) => jobs.filter((j) => j.w === w && j.kind === k).map((j) => j.r);
  const rs = of('play'), idle = of('idle'), without = of('without'), won = (a) => a.filter((r) => r.winner === 0).length;
  const wins = rs.filter((r) => r.winner === 0).length, len = rs.map((r) => r.seconds).sort((a, b) => a - b), most = (f) => Math.max(...rs.map((r) => r.peak[f]));
  const casts = rs.reduce((a, r) => a.map((v, i) => v + r.casts[0][i]), [0, 0, 0, 0, 0, 0]), theirs = rs.reduce((a, r) => a.map((v, i) => v + r.casts[1][i]), [0, 0, 0, 0, 0, 0]);
  console.log(`${String(w + 1).padStart(2)} ${names[w].name.padEnd(17)} won ${wins} of ${rs.length}; ${mmss(len[0])} to ${mmss(len.at(-1))}; most people ${most(0)} and ${most(1)}; met ${rs.map((r) => (r.met < 0 ? '-' : mmss(r.met))).join(' ')}; homes taken ${rs.map((r) => r.taken.join('-')).join(' ')}; cast ${casts.join(' ')} / ${theirs.join(' ')}${idle.length ? `; idle won ${idle.filter((r) => r.winner === 0).length} (${idle.map((r) => `${r.peak[0]}-${r.peak[1]} ${mmss(r.seconds)}`).join(', ')})` : ''}${without.length ? `; its power cast ${rs.map((r) => r.casts[0][names[w].brings]).join(' ')}; without it won ${won(without)}` : ''}`);
  const check = (ok, what) => { if (!ok) failed++, bad.push(`${w + 1} ${names[w].name}: ${what}`); };
  check(rs.every((r) => r.over) && idle.every((r) => r.over), 'a match never ended');
  check(len[0] >= 5 * 60 && len.at(-1) <= 18 * 60, `a match lasted ${mmss(len[0])} to ${mmss(len.at(-1))}`);
  if (process.argv.includes('--ends')) continue;
  check(wins >= 1 && (w > 2 || wins >= rs.length * 0.75), `won only ${wins} of ${rs.length}`);
  if (without.length) check(wins >= won(without) + SEEDS / 4, `won ${wins} with its power, and ${won(without)} without`);
  check(idle.every((r) => r.winner !== 0), 'control: a player who did nothing won');
}
console.log(bad.length ? bad.map((b) => `FAIL ${b}`).join('\n') : 'ok   every world ends, can be won, and is lost by doing nothing');
process.exit(failed ? 1 : 0);
