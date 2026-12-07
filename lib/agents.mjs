// Follows events.jsonl (written by relay.mjs from agent hooks) and keeps a small picture of
// what each agent session is doing. Nothing here talks to the agents; it only reads that file.
import { openSync, readSync, closeSync, fstatSync, existsSync } from 'node:fs';
import { basename } from 'node:path';
import { AGENT_STATE as ST } from './engine.mjs';

const KIND = { claude: 0, codex: 1 };
const NEEDS_YOU = new Set(['permission_prompt', 'elicitation_dialog', 'elicitation_url_dialog', 'agent_needs_input']);
const RANK = { [ST.wait]: 0, [ST.work]: 1, [ST.error]: 2, [ST.done]: 3, [ST.idle]: 4 };
export const NAMES = ['Claude Code', 'Codex', 'Agent'];

/** Plain single-width ASCII: the status line is terminal text, and must not carry anything that could misalign it. */
export const ascii = (s) => String(s ?? '').replace(/\s+/g, ' ').normalize('NFKD').replace(/[\u0300-\u036f]/g, '')
  .replace(/[\u2018\u2019\u2032]/g, "'").replace(/[\u201c\u201d\u2033]/g, '"').replace(/[\u2010-\u2015\u2212]/g, '-').replace(/\u2026/g, '...')
  .replace(/[\u00b5\u03bc]/g, 'u').replace(/\u00d7/g, 'x').replace(/[\u2192\u21d2]/g, '->').replace(/[\u00b7\u2022]/g, '-').replace(/[^\x20-\x7e]/g, '');

/** A message boiled down to one short plain sentence: no markdown, no code, at most n characters. */
export function gist(s, n = 64) {
  const t = ascii(String(s ?? '').replace(/```[\s\S]*?(```|$)/g, ' ').replace(/\[([^\]]*)\]\([^)]*\)/g, '$1'))
    .replace(/[`*~]/g, '').replace(/^[\s#>+|-]*(\d+[.)]\s+)?/, '').replace(/\s+/g, ' ').trim();
  const m = t.match(/^(.{12,}?[.!?])(\s|$)/);
  if (m && m[1].length <= n) return m[1];
  return t.length > n ? t.slice(0, n - 3).replace(/\s+\S*$/, '') + '...' : t;
}

export class AgentFeed {
  constructor(file, { fromStart = false } = {}) {
    this.file = file;
    this.offset = -1;          // -1: start at the current end of the file
    this.fromStart = fromStart;
    this.tail = '';
    this.sessions = new Map(); // key -> session
    this.slots = [null, null, null];
  }

  /** Read whatever was appended since the last call. Returns the events that deserve a fanfare. */
  poll(now = Date.now()) {
    const fanfare = [];
    if (existsSync(this.file)) {
      let fd;
      try {
        fd = openSync(this.file, 'r');
        const size = fstatSync(fd).size;
        if (this.offset < 0) this.offset = this.fromStart ? 0 : size;
        if (size < this.offset) { this.offset = 0; this.tail = ''; }          // truncated: start over
        while (this.offset < size) {
          const b = Buffer.alloc(Math.min(65536, size - this.offset));
          const n = readSync(fd, b, 0, b.length, this.offset);
          if (n <= 0) break;
          this.offset += n;
          this.tail += b.toString('utf8', 0, n);
        }
      } catch {} finally { if (fd !== undefined) closeSync(fd); }
      const lines = this.tail.split('\n');
      this.tail = lines.pop() ?? '';
      for (const line of lines) {
        if (!line) continue;
        let ev;
        try { ev = JSON.parse(line); } catch { continue; }
        const f = this.apply(ev);
        if (f) fanfare.push(f);
      }
    } else if (this.offset < 0) this.offset = 0;
    // forget sessions that have been quiet for a long time
    for (const [k, s] of this.sessions) {
      const quiet = now - s.last;
      if ((s.state === ST.done || s.state === ST.idle || s.state === ST.error) ? quiet > 30 * 60e3 : quiet > 3 * 3600e3) this.sessions.delete(k);
    }
    this.assignSlots();
    return fanfare.map((f) => ({ ...f, slot: this.slots.indexOf(f.key) })).filter((f) => f.slot >= 0);
  }

  apply(ev) {
    if (!ev || typeof ev !== 'object' || !ev.e || !ev.s) return null;
    const key = `${ev.a}:${ev.s}`, t = Number(ev.t) || Date.now();
    if (ev.e === 'SessionEnd') { this.sessions.delete(key); return null; }
    let s = this.sessions.get(key);
    if (!s) {
      s = { key, kind: KIND[ev.a] ?? 2, proj: ev.cwd ? basename(String(ev.cwd)) : '', state: ST.idle, detail: '', since: t, turnMs: 0, last: t, steps: 0 };
      this.sessions.set(key, s);
    }
    s.last = t;
    if (ev.cwd && !s.proj) s.proj = basename(String(ev.cwd));
    switch (ev.e) {
      case 'UserPromptSubmit':
        s.state = ST.work; s.since = t; s.detail = 'thinking'; s.steps = 0; return null;
      case 'PreToolUse':
        if (s.state !== ST.work) { if (s.state !== ST.wait) s.since = t; s.state = ST.work; }
        s.steps++;
        s.detail = (ev.sub ? 'subagent: ' : '') + (ev.d || 'working'); return null;
      case 'PermissionRequest':
        return this.needsYou(s, ev.d ? `approve: ${ev.d}` : 'waiting for your approval');
      case 'Notification':
        if (NEEDS_YOU.has(ev.n) || (!ev.n && /permission|approv|needs your/i.test(ev.m || ''))) return this.needsYou(s, gist(ev.m) || 'waiting for you');
        if (ev.n === 'idle_prompt' && s.state === ST.work) { s.state = ST.idle; s.detail = 'waiting for your next prompt'; }
        return null;
      case 'Stop':
        if (ev.sub) return null;
        if (s.state === ST.work || s.state === ST.wait) s.turnMs = t - s.since;
        s.state = ST.done;
        s.detail = [s.steps ? `${s.steps} step${s.steps === 1 ? '' : 's'}` : '', gist(ev.m)].filter(Boolean).join(': ');
        return { key, type: 1 };
      case 'StopFailure':
        s.state = ST.error; s.detail = ev.n || ev.m || ''; return { key, type: 3 };
      default: return null;
    }
  }

  needsYou(s, text) {
    const first = s.state !== ST.wait;
    s.state = ST.wait; s.detail = text;
    return first ? { key: s.key, type: 2 } : null;
  }

  /** Sessions keep their buoy while they last; the most urgent ones win when there are more than three. */
  assignSlots() {
    for (let i = 0; i < 3; i++) if (this.slots[i] && !this.sessions.has(this.slots[i])) this.slots[i] = null;
    const waiting = [...this.sessions.values()].filter((s) => !this.slots.includes(s.key)).sort((a, b) => RANK[a.state] - RANK[b.state] || b.last - a.last);
    for (const s of waiting) {
      let i = this.slots.indexOf(null);
      if (i < 0) {
        let worst = -1, wr = RANK[s.state];
        for (let k = 0; k < 3; k++) { const r = RANK[this.sessions.get(this.slots[k]).state]; if (r > wr) { wr = r; worst = k; } }
        i = worst;
      }
      if (i >= 0) this.slots[i] = s.key;
    }
  }

  /** What to show in slot i right now, or null. */
  view(i, now = Date.now()) {
    const s = this.slots[i] && this.sessions.get(this.slots[i]);
    if (!s) return null;
    const secs = s.state === ST.done ? s.turnMs / 1000 : s.state === ST.idle ? 0 : (now - s.since) / 1000;
    return { kind: s.kind, state: s.state, secs: Math.max(0, Math.round(secs)), proj: ascii(s.proj), text: ascii(s.detail) };
  }

  /** One line for the window title: the most urgent session. */
  headline(now = Date.now()) {
    const all = [...this.sessions.values()].sort((a, b) => RANK[a.state] - RANK[b.state] || b.last - a.last);
    if (!all.length) return '';
    const s = all[0], word = ['working', 'needs you', 'finished', 'error', 'idle'][s.state];
    return `${NAMES[s.kind]} ${word}${s.proj ? ' · ' + s.proj : ''}`;
  }
}
