#!/usr/bin/env node
// rd.mjs: one romdev tool call on this machine's server (127.0.0.1:7331, ROMDEV_URL to change it), for working by hand:
//   node scripts/rd.mjs <tool> '<json args>'   (session: RD_SESSION, default "groundswell")
const [tool, args = '{}'] = process.argv.slice(2);
const base = process.env.ROMDEV_URL || 'http://127.0.0.1:7331';
const r = await fetch(`${base}/tool/${tool}`, { method: 'POST', headers: { 'content-type': 'application/json', 'x-romdev-session': process.env.RD_SESSION || 'groundswell' }, body: args });
const t = await r.text();
const max = +(process.env.RD_MAX || 8000);
console.log(t.length > max ? t.slice(0, max) + '...' : t);
