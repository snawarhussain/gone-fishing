#!/usr/bin/env node
// Runs the engine headless and records exactly the bytes a terminal would receive.
// usage: node tools/shot.mjs NAME COLSxROWS FRAMES [game options] [--keys STR --keyrate N] [--resize "F:CxR,..."] [--agents]
//   keys: _ space, < > ^ | arrows, ! enter, ~ esc, # tab, . nothing, anything else itself
import { writeFileSync } from 'node:fs';
import { spawnSync } from 'node:child_process';
import { loadEngine, KEY, GET } from '../lib/engine.mjs';
import { parseArgs, applyOptions } from '../lib/args.mjs';

const [name, size, framesS, ...rest] = process.argv.slice(2);
const o = parseArgs(rest);
let [cols, rows] = size.split('x').map(Number);
const frames = Number(framesS), keyrate = Number(o.keyrate ?? 6), script = o.keys ?? '';
const resizes = new Map((o.resize ?? '').split(',').filter(Boolean).map((s) => { const [f, sz] = s.split(':'); return [Number(f), sz.split('x').map(Number)]; }));
const KEYMAP = { _: 32, '<': KEY.left, '>': KEY.right, '^': KEY.up, '|': KEY.down, '!': KEY.enter, '~': KEY.esc, '#': KEY.tab };

const eng = loadEngine();
eng.init(Number(o.seed ?? 7));
applyOptions(eng, o);
eng.resize(cols, rows);
const chunks = [];
let bytes = 0, work = 0n, lastState = -1;
for (let f = 0; f < frames; f++) {
  if (resizes.has(f)) { [cols, rows] = resizes.get(f); eng.resize(cols, rows); }
  if (script && f % keyrate === 0 && f / keyrate < script.length) {
    const c = script[f / keyrate];
    if (c !== '.') eng.key(KEYMAP[c] ?? c.charCodeAt(0));
  }
  if (o.agents) {
    if (f === 5) eng.agent(0, 0, 0, 134, 'mrtini', 'Edit src/epg/phase_graph.py');
    if (f === 5) eng.agent(1, 1, 1, 12, 'webapp', 'approve: npm run build');
    if (f === o.agents_done_at) eng.agentEvent(0, 1);
    if (typeof o.agents === 'string' || f === frames - 45) { eng.agent(0, 0, 2, 222, 'mrtini', 'Added the slice-profile test and fixed the sign'); eng.agentEvent(0, 1); o.agents = false; }
  }
  const t0 = process.hrtime.bigint();
  const out = eng.frame(1000 / 30);
  work += process.hrtime.bigint() - t0;
  if (process.env.GF_TRACE && eng.get(GET.state) !== lastState) { lastState = eng.get(GET.state); console.error(`frame ${f} state ${lastState} waterline ${eng.get(GET.waterline)}`); }
  if (out) { chunks.push(Buffer.from(out)); bytes += out.length; }
}
console.error(`${cols}x${rows}: ${(Number(work) / frames / 1e6).toFixed(3)} ms/frame, ${(bytes / frames / 1000).toFixed(1)} kB/frame, caught ${eng.get(GET.caught)}, scale ${eng.get(GET.scale) / 100}`);
if (name !== '-') {
  const base = new URL(`../shots/${name}`, import.meta.url).pathname;
  writeFileSync(base + '.bin', Buffer.concat(chunks));
  const r = spawnSync('python3', [new URL('./vt2png.py', import.meta.url).pathname, base + '.bin', `${cols}x${rows}`, base + '.png', process.env.CW ?? '8'], { stdio: 'inherit' });
  if (r.status) process.exit(r.status);
}
