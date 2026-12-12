// Whole matches with no engine and no GPU (groundswell_soak): the newcomer bot (the hints on the screen and nothing
// else, at a person's pace) against the rival god at each level, over several seeds. There is no clock: the last battle
// comes only when a god casts The Call, so every match that went to it was called, and the table says by whom and when.
// Every match must end, between 5 and 25 minutes; the newcomer wins most matches against the gentle rival. CONTROL: a player who does nothing must not
// win one. With 24 seeds or more the levels are held apart: the newcomer beats gentle 4 times in 5, fair 1 in 2, fierce 1
// in 10; the skilled bot (--player skilled) beats fair 3 in 4, fierce 2 in 5. The table is the report.
//   node tests/groundswell-matches.mjs [--soak <path>] [--seeds n] [--player newcomer]
import { spawn } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { availableParallelism } from 'node:os';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const arg = (k, d) => (process.argv.includes(k) ? process.argv[process.argv.indexOf(k) + 1] : d);
const soak = resolve(arg('--soak', join(ROOT, 'build/native/games/groundswell/groundswell_soak')));
if (!existsSync(soak)) { console.error('no groundswell_soak: build it (scripts/build.sh), or --soak <path>'); process.exit(2); }
const SEEDS = +arg('--seeds', 12), FROM = +arg('--from', 0);
const run = (args) => new Promise((res, rej) => {
  const p = spawn(soak, args.map(String));
  let out = '';
  p.stdout.on('data', (d) => { out += d; });
  p.on('close', (c) => (c ? rej(new Error(`${args.join(' ')}: exit ${c}`)) : res(JSON.parse(out.trim().split('\n').at(-1)))));
});
const jobs = [];
for (const [player, rival] of [...arg('--rivals', 'gentle,fair,fierce').split(',').map((r) => [arg('--player', 'newcomer'), r]), ...(process.argv.includes('--no-idle') ? [] : [['idle', 'gentle']])])
  for (let seed = 1; seed <= SEEDS; seed++) jobs.push({ player, rival, seed: FROM + seed });
let next = 0;
await Promise.all(Array.from({ length: Math.max(1, Math.min(+arg('--jobs', 8), availableParallelism() - 2)) }, async () => {
  while (next < jobs.length) { const j = jobs[next++]; j.r = await run(['--seed', j.seed, '--player', j.player, '--rival', j.rival, '--seconds', 2400, '--every', 2400]); }
}));
let failed = 0;
const check = (ok, what) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) failed++; };
const mmss = (s) => `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;
for (const [player, rival] of [...new Map(jobs.map((j) => [`${j.player} ${j.rival}`, [j.player, j.rival]])).values()]) {
  const rs = jobs.filter((j) => j.player === player && j.rival === rival).map((j) => j.r);
  const wins = rs.filter((r) => r.winner === 0).length, len = rs.map((r) => r.seconds).sort((a, b) => a - b), stalled = rs.filter((r) => !r.over).length;
  const full = rs.reduce((a, r) => a + r.mana_full, 0) / rs.length;
  const p90 = len[Math.min(len.length - 1, Math.floor(len.length * 0.9))], called = (f) => rs.filter((r) => r.caller === f).map((r) => r.called).sort((a, b) => a - b);
  console.log(`     ${player} against ${rival}: ${wins} of ${rs.length} won; length ${mmss(len[0])} to ${mmss(len.at(-1))}, middle ${mmss(len[len.length >> 1])}, 9 in 10 by ${mmss(p90)}; ${rs.filter((r) => r.clash).length} went to the last battle; ${stalled} stalled; mana at its most ${Math.round(full * 100)}% of the time`);
  console.log(`       the Call: the player cast it in ${called(0).length} (${called(0).length ? `middle ${mmss(called(0)[called(0).length >> 1])}` : '-'}), the rival in ${called(1).length} (${called(1).length ? `middle ${mmss(called(1)[called(1).length >> 1])}` : '-'}), nobody in ${rs.filter((r) => r.caller < 0).length}`);
  check(rs.every((r) => !r.clash || r.caller >= 0), `${player} against ${rival}: no last battle came uncalled`);
  const tot = (k, f) => rs.reduce((a, r) => a.map((v, i) => v + r[k][f][i]), rs[0][k][f].map(() => 0)).map((v) => (v / rs.length).toFixed(1)).join(' ');
  console.log(`       powers a match (landbreak mire champion firemount tide call): player ${tot('casts', 0)}, rival ${tot('casts', 1)}; homes they took (landbreak mire champion firemount): player ${tot('struck', 0)}, rival ${tot('struck', 1)}`);
  check(!stalled && len.at(-1) <= 25 * 60 && (player === 'idle' || len[0] >= 5 * 60), `${player} against ${rival}: every match ends, in 5 to 25 minutes`);
  if (player === 'newcomer' && rival === 'gentle') check(wins >= rs.length * 0.6, `the newcomer beats the gentle rival (${wins} of ${rs.length})`);
  const band = { 'newcomer fair': [0.28, 0.60], 'newcomer fierce': [0, 0.22], 'skilled gentle': [0.85, 1], 'skilled fair': [0.70, 0.80], 'skilled fierce': [0.28, 0.58] }[`${player} ${rival}`];
  if (band && rs.length >= 24) check(wins >= rs.length * band[0] && wins <= rs.length * band[1], `${player} against ${rival}: ${wins} of ${rs.length}, within ${band.map((b) => Math.round(b * 100)).join(' to ')} in a hundred`);
  if (player === 'idle') check(wins === 0, `control: a player who does nothing wins none (${wins})`);
}
process.exit(failed ? 1 : 0);
