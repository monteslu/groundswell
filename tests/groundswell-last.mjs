// The last battle alone (groundswell_soak --share), with no engine and no GPU: the skilled bot and the fair rival play
// 700 seconds, the hill rises, and as the battle begins the world's people are shared out anew. Then the player's side
// does nothing (idle), or fights as the skilled bot does. Doing nothing with 55 in a hundred of the people is no sure
// thing; acting well with 40 to 45 wins a fair share. CONTROLS: nobody acting on either side at 50, which must be about
// even; doing nothing with 42.5, which must win a good deal less than acting does. And the narrow way: with 40 and 45 in
// a hundred, at their flag, on level ground five tiles wide with the sea on both sides and on open ground of the same
// height, nobody acting: the first must win a good deal more. There is no clock on it: every battle must end of itself,
// even when both hosts stand at their flags apart and neither will come to the other (both with half the people). The table is the report.
//   node tests/groundswell-last.mjs [--soak <path>] [--seeds n] [--from n] [--ends]   (--ends: only that every battle ends)
import { spawn } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { availableParallelism } from 'node:os';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const arg = (k, d) => (process.argv.includes(k) ? process.argv[process.argv.indexOf(k) + 1] : d);
const soak = resolve(arg('--soak', join(ROOT, 'build/native/games/groundswell/groundswell_soak')));
if (!existsSync(soak)) { console.error('no groundswell_soak: build it (scripts/build.sh), or --soak <path>'); process.exit(2); }
const SEEDS = +arg('--seeds', 80), FROM = +arg('--from', 0), ENDS = process.argv.includes('--ends');
const ROWS = [
  { who: 'idle', share: 0.55, band: [0.60, 0.86] },
  { who: 'skilled', share: 0.40 },
  { who: 'skilled', share: 0.425 },
  { who: 'skilled', share: 0.45 },
  { who: 'idle', share: 0.425 },
  { who: 'idle', share: 0.50, rival: 'idle', band: [0.32, 0.68] },
  ...[0, 1].flatMap((lay) => [0.40, 0.45].map((share) => ({ who: 'idle', share, rival: 'idle', lay, ground: lay ? ', at its flag on a narrow way' : ', at its flag on open ground' }))),
  { who: 'idle', share: 0.50, rival: 'idle', lay: 0, hold: 2, ground: ', both at their flags, apart' },
];
const jobs = ROWS.flatMap((row) => Array.from({ length: SEEDS }, (_, i) => ({ row, seed: FROM + 1 + i })));
let next = 0;
await Promise.all(Array.from({ length: Math.max(1, Math.min(+arg('--jobs', 12), availableParallelism() - 2)) }, async () => {
  while (next < jobs.length) {
    const j = jobs[next++];
    j.r = await new Promise((res, rej) => {
      const p = spawn(soak, ['--seed', j.seed, '--player', 'skilled', '--rival', 'fair', '--seconds', 2400, '--every', 2400, '--at', 700, '--share', j.row.share, '--then', j.row.who, ...(j.row.rival ? ['--rthen', j.row.rival] : []), ...(j.row.ground ? ['--lay', j.row.lay, '--hold', j.row.hold ?? 1] : [])].map(String));
      let out = '';
      p.stdout.on('data', (d) => { out += d; });
      p.on('close', (c) => (c ? rej(new Error(`exit ${c}`)) : res(JSON.parse(out.trim().split('\n').at(-1)))));
    });
  }
}));
let failed = 0;
const check = (ok, what) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) failed++; };
for (const row of ROWS) {
  const rs = jobs.filter((j) => j.row === row && j.r.clash).map((j) => j.r), long = rs.map((r) => r.fought).sort((a, b) => a - b);
  row.n = rs.length, row.wins = rs.filter((r) => r.winner === 0).length;
  console.log(`     ${row.who} with ${Math.round(row.share * 1000) / 10} in a hundred against ${row.rival ? 'a rival that does nothing' : 'fair'}${row.ground ?? ''}: won ${row.wins} of ${row.n} (${Math.round(100 * row.wins / row.n)}%); a battle of ${long[0]} to ${long.at(-1)} seconds, the middle one ${long[long.length >> 1]}`);
  check(rs.length === jobs.filter((j) => j.row === row).length && rs.every((r) => r.over) && long.at(-1) <= 420, `every one ends of itself (no clock), within seven minutes (${long.at(-1)} seconds the longest)`);
  if (row.band && !ENDS) check(row.wins >= row.n * row.band[0] && row.wins <= row.n * row.band[1], `within ${row.band.map((b) => Math.round(b * 100)).join(' to ')} in a hundred`);
}
if (!ENDS) {
  const s = ROWS.filter((r) => r.who === 'skilled'), w = s.reduce((a, r) => a + r.wins, 0) / s.reduce((a, r) => a + r.n, 0), idle = ROWS[4].wins / ROWS[4].n;
  check(w >= 0.25 && w <= 0.47, `acting well with 40 to 45 in a hundred wins ${Math.round(w * 100)}%`);
  const on = (lay) => { const r = ROWS.filter((q) => q.ground && q.lay === lay && !q.hold); return r.reduce((a, q) => a + q.wins, 0) / r.reduce((a, q) => a + q.n, 0); };
  check(on(1) >= on(0) + 0.25, `a narrow way: ${Math.round(on(1) * 100)}% won on it, and ${Math.round(on(0) * 100)}% on open ground`);
  check(idle < w * 0.6, `control: doing nothing there wins ${Math.round(idle * 100)}%`);
}
process.exit(failed ? 1 : 0);
