#!/usr/bin/env node
// gone-fishing relay. Agent hooks (Claude Code, Codex) run this with the hook's JSON on stdin.
// It appends one short line to events.jsonl next to this file, and only while a game is open.
// It never prints anything and always exits 0, so it cannot block or change what the agent does.
// Installed by `gone-fishing connect`, removed by `gone-fishing disconnect`.
import { appendFileSync, statSync } from 'node:fs';
import { basename, dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const dir = dirname(fileURLToPath(import.meta.url));
const clip = (s, n) => String(s ?? '').replace(/\s+/g, ' ').trim().slice(0, n);
// the first line of a message that actually says something (skips code fences, rules and table borders)
const firstLine = (s) => String(s ?? '').replace(/```[\s\S]*?(```|$)/g, '\n').split('\n').map((l) => l.trim()).find((l) => /[A-Za-z0-9]{2}/.test(l) && !/^[|=\-_*#\s:]+$/.test(l)) ?? '';

function describe(tool, ti) {
  if (!tool) return '';
  const file = ti.file_path || ti.path || ti.notebook_path;
  const t = String(tool);
  if (/^(Bash|PowerShell|shell|exec|local_shell|exec_command)$/i.test(t)) return ti.description ? clip(ti.description, 90) : '$ ' + clip(Array.isArray(ti.command) ? ti.command.join(' ') : ti.command, 88);
  if (/^(Edit|MultiEdit|Write|NotebookEdit|apply_patch)$/i.test(t)) return (t === 'Write' ? 'Write ' : 'Edit ') + (file ? basename(String(file)) : 'files');
  if (/^Read$/i.test(t)) return 'Read ' + (file ? basename(String(file)) : '');
  if (/^(Grep|Glob)$/i.test(t)) return t + ' ' + clip(ti.pattern, 60);
  if (/^WebSearch$/i.test(t)) return 'Search: ' + clip(ti.query, 70);
  if (/^WebFetch$/i.test(t)) { try { return 'Fetch ' + new URL(ti.url).host; } catch { return 'Fetch a page'; } }
  if (/^(Task|Agent)$/i.test(t)) return 'Subagent: ' + clip(ti.description || ti.subagent_type, 70);
  if (/^TodoWrite|^Task(Create|Update)$/i.test(t)) return 'Updating the plan';
  if (t.startsWith('mcp__')) return clip(t.split('__').slice(1).join(' '), 60);
  return clip(t, 40);
}

let buf = '';
process.stdin.setEncoding('utf8');
process.stdin.on('data', (d) => { if (buf.length < 4_000_000) buf += d; });
process.stdin.on('error', () => process.exit(0));
process.stdin.on('end', () => {
  try {
    if (Date.now() - statSync(join(dir, 'running')).mtimeMs > 30_000) return;     // no game open: record nothing
    const events = join(dir, 'events.jsonl');
    try { if (statSync(events).size > 2_000_000) return; } catch {}
    const j = JSON.parse(buf);
    const ev = {
      t: Date.now(),
      a: clip(process.argv[2] || 'agent', 12),
      e: clip(j.hook_event_name, 32),
      s: clip(j.session_id, 64),
      cwd: clip(j.cwd, 300),
      d: describe(j.tool_name, j.tool_input || {}),
      m: clip(j.message ?? (j.last_assistant_message ? firstLine(j.last_assistant_message) : j.error) ?? '', 160),
      n: clip(j.notification_type ?? j.reason ?? j.source ?? '', 40),
      sub: j.agent_id ? 1 : 0,
    };
    appendFileSync(events, JSON.stringify(ev) + '\n', { mode: 0o600 });
  } catch {}
});
