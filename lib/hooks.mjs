// `gone-fishing connect` / `disconnect`: add or remove the status hooks in Claude Code and Codex.
// Both agents run a command on lifecycle events and pass it JSON on stdin; ours is relay.mjs.
// Every change is limited to entries that run our relay, the original file is backed up once,
// and disconnect removes exactly what connect added.
import { existsSync, readFileSync, writeFileSync, copyFileSync, renameSync, rmSync, chmodSync } from 'node:fs';
import { homedir } from 'node:os';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { P, ensureHome } from './paths.mjs';

const slash = (p) => p.replace(/\\/g, '/');
const relayCommand = (agent) => `"${slash(process.execPath)}" "${slash(P.relay)}" ${agent}`;
const isOurs = (h) => typeof h?.command === 'string' && /relay\.mjs" (claude|codex)$/.test(h.command) && (h.command.includes('.gone-fishing/') || h.command.includes(slash(P.relay)));

export const TARGETS = {
  claude: {
    name: 'Claude Code',
    dir: () => process.env.CLAUDE_CONFIG_DIR || join(homedir(), '.claude'),
    file: 'settings.json',
    // long-standing events only, so older Claude Code versions accept the file
    events: ['SessionStart', 'UserPromptSubmit', 'PreToolUse', 'Notification', 'Stop', 'SessionEnd'],
    after: 'New Claude Code sessions pick this up. In a session that is already open, run /hooks once to review it.',
  },
  codex: {
    name: 'Codex',
    dir: () => process.env.CODEX_HOME || join(homedir(), '.codex'),
    file: 'hooks.json',
    events: ['SessionStart', 'UserPromptSubmit', 'PreToolUse', 'PermissionRequest', 'Stop', 'SessionEnd'],
    after: 'Codex skips new hooks until you trust them: open /hooks in Codex (or Settings > Hooks in the app) and approve the gone-fishing entries.',
  },
};

function readJson(file) {
  if (!existsSync(file)) return {};
  const j = JSON.parse(readFileSync(file, 'utf8'));
  if (!j || typeof j !== 'object' || Array.isArray(j)) throw new Error('not a JSON object');
  return j;
}
function writeJson(file, j) {
  const tmp = file + '.gone-fishing.tmp';
  writeFileSync(tmp, JSON.stringify(j, null, 2) + '\n', { mode: 0o600 });
  renameSync(tmp, file);
}
function strip(j) {                      // remove our handlers; returns how many were removed
  let n = 0;
  if (!j.hooks || typeof j.hooks !== 'object') return 0;
  for (const ev of Object.keys(j.hooks)) {
    if (!Array.isArray(j.hooks[ev])) continue;
    j.hooks[ev] = j.hooks[ev].filter((group) => {
      if (!Array.isArray(group?.hooks)) return true;
      const before = group.hooks.length;
      group.hooks = group.hooks.filter((h) => !isOurs(h));
      n += before - group.hooks.length;
      return group.hooks.length > 0 || before === 0;
    });
    if (!j.hooks[ev].length) delete j.hooks[ev];
  }
  if (!Object.keys(j.hooks).length) delete j.hooks;
  return n;
}

export function hooksInstalled() {
  for (const t of Object.values(TARGETS)) {
    try { if (JSON.stringify(readJson(join(t.dir(), t.file)).hooks ?? {}).includes('relay.mjs')) return true; } catch {}
  }
  return false;
}

export function connect(which) {
  const lines = [];
  ensureHome();
  copyFileSync(fileURLToPath(new URL('./relay.mjs', import.meta.url)), P.relay);
  try { chmodSync(P.relay, 0o644); } catch {}
  lines.push(`relay script: ${P.relay}`);
  for (const [id, t] of Object.entries(TARGETS)) {
    if (which && which !== id) continue;
    const dir = t.dir(), file = join(dir, t.file);
    if (!existsSync(dir)) { lines.push(`${t.name}: no ${dir}, skipped (install or run it once, then connect again)`); continue; }
    let j;
    try { j = readJson(file); } catch (e) { lines.push(`${t.name}: left ${file} alone, it is not plain JSON (${e.message})`); continue; }
    const existed = existsSync(file);
    strip(j);
    j.hooks ??= {};
    for (const ev of t.events) (j.hooks[ev] ??= []).push({ hooks: [{ type: 'command', command: relayCommand(id), async: true, timeout: 10 }] });
    if (existed && !existsSync(file + '.before-gone-fishing')) copyFileSync(file, file + '.before-gone-fishing');
    writeJson(file, j);
    lines.push(`${t.name}: added ${t.events.length} hooks to ${file}${existed ? ' (original kept as ' + t.file + '.before-gone-fishing)' : ''}`);
    lines.push(`  ${t.after}`);
  }
  return lines;
}

export function disconnect() {
  const lines = [];
  for (const t of Object.values(TARGETS)) {
    const file = join(t.dir(), t.file);
    if (!existsSync(file)) continue;
    try {
      const j = readJson(file), n = strip(j);
      if (!n) continue;
      if (!Object.keys(j).length && t.file === 'hooks.json') rmSync(file);
      else writeJson(file, j);
      lines.push(`${t.name}: removed ${n} hooks from ${file}`);
    } catch (e) { lines.push(`${t.name}: could not edit ${file} (${e.message}); remove the lines that mention gone-fishing by hand`); }
  }
  rmSync(P.relay, { force: true });
  rmSync(P.events, { force: true });
  if (!lines.length) lines.push('no gone-fishing hooks were installed');
  return lines;
}
