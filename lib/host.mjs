// The host: owns the terminal, the clock, the save file and the agent feed, and drives the engine.
import { readFileSync, writeFileSync, writeSync, renameSync, rmSync, utimesSync, closeSync, openSync } from 'node:fs';
import { homedir } from 'node:os';
import { join } from 'node:path';
import { loadEngine, OPT, GET, KEY } from './engine.mjs';
import { applyOptions } from './args.mjs';
import { AgentFeed } from './agents.mjs';
import { hooksInstalled } from './hooks.mjs';
import { P, ensureHome } from './paths.mjs';

// Inline (the default): the game takes the lower rows of the normal screen. Your prompt, the command
// you typed and your history stay above it, and when you quit the rows are handed back.
// --full uses the alternate screen instead, like an editor does.
const HIDE = '\x1b[?25l\x1b[?7l';                         // hide cursor, no autowrap
const SHOW = '\x1b[0m\x1b[?7h\x1b[?25h';
const ALT_ON = '\x1b[?1049h\x1b[2J', ALT_OFF = '\x1b[?1049l';

function* parseKeys(b) {
  const ARROWS = { 65: KEY.up, 66: KEY.down, 67: KEY.right, 68: KEY.left, 90: KEY.backtab };
  for (let i = 0; i < b.length; i++) {
    const c = b[i];
    if (c === 0x1b) {
      if (i + 1 < b.length && (b[i + 1] === 0x5b || b[i + 1] === 0x4f)) {
        i += 2;
        while (i < b.length && (b[i] < 0x40 || b[i] > 0x7e)) i++;
        if (ARROWS[b[i]]) yield ARROWS[b[i]];
      } else yield KEY.esc;
    } else if (c === 13 || c === 10) yield KEY.enter;
    else if (c === 3) yield -1;                           // ctrl-c
    else if (c === 9) yield KEY.tab;
    else if (c >= 32 && c < 127) yield c >= 65 && c <= 90 ? c + 32 : c;
  }
}

function truecolor(o) {
  if (o['256']) return 0;
  if (o.truecolor) return 1;
  const ct = process.env.COLORTERM || '';
  if (/truecolor|24bit/.test(ct)) return 1;
  return process.env.TERM_PROGRAM === 'Apple_Terminal' ? 0 : 1;      // older Terminal.app has 256 colours only
}

export function runGame(o) {
  const out = process.stdout, inp = process.stdin;
  if (!out.isTTY || !inp.isTTY) { console.error('gone-fishing needs an interactive terminal.'); process.exit(1); }
  ensureHome();
  const eng = loadEngine();
  eng.init((Date.now() ^ (process.pid << 10)) | 0);
  if (!o.fresh) {
    let text = '';
    try { text = readFileSync(P.save, 'utf8'); } catch { try { text = readFileSync(join(homedir(), '.stillwater'), 'utf8'); } catch {} }
    if (text) eng.load(text);
  }
  eng.set(OPT.truecolor, truecolor(o));
  applyOptions(eng, o);
  const fps = Math.min(120, Math.max(5, Number(o.fps ?? 30) || 30));
  eng.set(OPT.fps, fps);
  eng.set(OPT.hintConnect, hooksInstalled() ? 0 : 1);
  const size = () => [out.columns || 80, out.rows || 24];
  const full = !!o.full, started = Date.now();
  let top = 0;                                              // terminal row where the picture starts
  const place = (first) => {
    const [C, R] = size();
    if (full) { eng.resize(C, R); return; }
    const reserve = process.env.GONE_FISHING_WINDOW ? 2 : Math.min(6, Math.max(3, Math.round(R * 0.1)));
    const rows = Math.max(Math.min(12, R), Math.min(R, Number(o.rows) || R - reserve));
    top = R - rows;
    // first time: push the history up just far enough to free our rows. After a resize the terminal
    // has re-wrapped everything on screen, so start from a clean screen instead.
    out.write(first ? '\n'.repeat(rows - 1) : '\x1b[2J');
    eng.set(OPT.rowOffset, top);
    eng.resize(C, rows);
  };
  eng.set(OPT.inline, full ? 0 : 1);

  const save = () => {
    if (o.fresh) return;
    try { writeFileSync(P.save + '.tmp', eng.save(), { mode: 0o600 }); renameSync(P.save + '.tmp', P.save); } catch {}
  };
  const touch = () => { try { const d = new Date(); utimesSync(P.running, d, d); } catch { try { closeSync(openSync(P.running, 'w')); } catch {} } };

  let closed = false, timer = null;
  const restore = () => {
    if (closed) return;
    closed = true;
    clearTimeout(timer);
    // hand the rows back: erase the picture, put the cursor where it started, and leave a short report in the scrollback
    const r = eng.report(), mins = Math.max(1, Math.round((Date.now() - started) / 60000));
    const dim = (t) => `\x1b[2m${t}\x1b[0m`;
    let text = `gone fishing  ${dim(`${mins} min at ${r.place}`)}  ${r.fish ? `${r.fish} fish  +${r.coins} coins` : dim('nothing landed this time')}\n`;
    if (r.catches.length) text += dim('  ' + r.catches.slice(-8).map((c) => `${c.name} ${c.cm} cm${c.isNew ? ' (new)' : ''}`).join(',  ')) + '\n';
    try { writeSync(1, (full ? SHOW + ALT_OFF : `${SHOW}\x1b[${top + 1};1H\x1b[J`) + '\x1b]2;\x07' + text); } catch {}
    try { inp.setRawMode(false); } catch {}
    save();
    rmSync(P.running, { force: true });
  };
  const finish = (code = 0) => { restore(); process.exit(code); };
  process.on('exit', restore);
  for (const s of ['SIGINT', 'SIGTERM', 'SIGHUP']) process.on(s, () => finish(0));

  inp.setRawMode(true);
  inp.resume();
  out.write(HIDE + (full ? ALT_ON : ''));
  place(true);
  inp.on('data', (b) => { for (const k of parseKeys(b)) { if (k < 0) return finish(0); eng.key(k); } });
  out.on('resize', () => place(false));

  // ---- agents: read the hook feed twice a second
  const feed = new AgentFeed(P.events);
  let title = null, beat = 0;
  const agents = () => {
    if (closed) return;
    if (beat++ % 8 === 0) touch();
    const now = Date.now();
    const fanfare = feed.poll(now);
    for (let i = 0; i < 3; i++) {
      const v = feed.view(i, now);
      if (v) eng.agent(i, v.kind, v.state, v.secs, v.proj, v.text); else eng.agent(i, -1);
    }
    for (const f of fanfare) { eng.agentEvent(f.slot, f.type); if (o.bell && f.type !== 3) out.write('\x07'); }
    const h = feed.headline(now), t = h ? `gone fishing | ${h}` : 'gone fishing';
    if (t !== title) { title = t; out.write(`\x1b]2;${t.replace(/[\x00-\x1f\x7f]/g, '')}\x07`); }
    const d = new Date();
    eng.set(OPT.wallHour, Math.round((d.getHours() + d.getMinutes() / 60 + d.getSeconds() / 3600) * 100));
  };
  touch();
  agents();
  const agentTimer = setInterval(agents, 500);
  agentTimer.unref?.();

  // ---- frames
  let prev = performance.now(), blocked = false, accUs = 0, accBytes = 0, accN = 0;
  out.on('drain', () => { blocked = false; });
  const step = () => {
    if (closed) return;
    const now = performance.now(), dt = now - prev;
    if (!blocked) {                     // if the terminal is still chewing on the last frame, skip this one
      prev = now;
      const view = eng.frame(dt);
      accUs += (performance.now() - now) * 1000;
      if (view) { accBytes += view.length; blocked = !out.write(Buffer.from(view)); }
      if (++accN >= 20) { eng.set(OPT.perfUs, accUs / accN); eng.set(OPT.perfBytes, accBytes / accN); accUs = accBytes = accN = 0; }
      if (eng.get(GET.saveDirty)) save();
      if (eng.get(GET.quit)) return finish(0);
    }
    timer = setTimeout(step, Math.max(1, 1000 / fps - (performance.now() - now)));
  };
  step();
}
