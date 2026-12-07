// Opens a terminal window with a small font, so the picture gets its full resolution and nothing in
// the terminal you launched from changes. It is an ordinary terminal: the window shows the command it
// ran, the game draws below it, and when you quit you are left at your shell prompt in that window.
// Only iTerm2 needs a file (a temporary dynamic profile); it is removed when that window's shell ends.
import { spawn, spawnSync } from 'node:child_process';
import { existsSync, writeFileSync, mkdirSync, chmodSync } from 'node:fs';
import { homedir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { P, HOME_DIR, ensureHome } from './paths.mjs';

const BIN = fileURLToPath(new URL('../bin/gone-fishing.mjs', import.meta.url));
const TITLE = 'gone fishing';
const sq = (s) => `'${String(s).replace(/'/g, `'\\''`)}'`;
const which = (cmd) => {
  const r = spawnSync(process.platform === 'win32' ? 'where' : 'which', [cmd], { encoding: 'utf8' });
  return r.status === 0 ? r.stdout.split(/\r?\n/)[0].trim() : null;
};
export const ITERM_PROFILE = join(homedir(), 'Library', 'Application Support', 'iTerm2', 'DynamicProfiles', 'gone-fishing.json');

/** Which terminal to open the window in: the one you are in if we know how, else one that is installed. */
export function pickTerminal(pref) {
  const e = process.env, mac = process.platform === 'darwin';
  if (pref) return pref;
  if (process.platform === 'win32' || e.SSH_CONNECTION || e.SSH_TTY) return 'here';
  if (!mac && !e.DISPLAY && !e.WAYLAND_DISPLAY) return 'here';
  const have = {
    ghostty: mac ? existsSync('/Applications/Ghostty.app') : !!which('ghostty'),
    kitty: mac ? existsSync('/Applications/kitty.app') || !!which('kitty') : !!which('kitty'),
    'gnome-terminal': !mac && !!which('gnome-terminal'),
    iterm2: mac && existsSync('/Applications/iTerm.app'),
    terminal: mac,
  };
  const current = e.TERM_PROGRAM === 'ghostty' || e.GHOSTTY_RESOURCES_DIR ? 'ghostty'
    : e.KITTY_WINDOW_ID || e.TERM === 'xterm-kitty' ? 'kitty'
    : e.TERM_PROGRAM === 'iTerm.app' ? 'iterm2'
    : e.TERM_PROGRAM === 'Apple_Terminal' ? 'terminal'
    : e.GNOME_TERMINAL_SCREEN || e.GNOME_TERMINAL_SERVICE ? 'gnome-terminal' : null;
  if (current && have[current]) return current;
  return ['ghostty', 'kitty', 'gnome-terminal', 'iterm2', 'terminal'].find((t) => have[t]) ?? 'here';
}

/** The commands that would open the window. Each step is [program, args]; `files` are written first. */
export function plan(term, { cols, rows, fontSize, gameArgs }) {
  const binDir = join(HOME_DIR, 'bin'), shown = gameArgs.length ? ' ' + gameArgs.join(' ') : '';
  const after = term === 'iterm2' ? `"\${SHELL:-/bin/sh}"\nrm -f ${sq(ITERM_PROFILE)}\n` : `exec "\${SHELL:-/bin/sh}"\n`;
  const script = `#!/bin/sh
# written by gone-fishing: runs the game in the window it opened, then leaves you in your shell
export GONE_FISHING_WINDOW=1
${process.env.GONE_FISHING_HOME ? `export GONE_FISHING_HOME=${sq(HOME_DIR)}\n` : ''}PATH=${sq(binDir)}:"$PATH"; export PATH
printf '\\033[2m$\\033[0m gone-fishing%s\\n\\n' ${sq(shown)}
${sq(process.execPath)} ${sq(BIN)} ${gameArgs.map(sq).join(' ')}
${after}`;
  // so that typing "gone-fishing" at that prompt starts it again, right there
  const wrapper = `#!/bin/sh\nexec ${sq(process.execPath)} ${sq(BIN)} "$@"\n`;
  const files = [[P.launch, script, 0o700], [join(binDir, 'gone-fishing'), wrapper, 0o755]];
  rows += 2;                                   // one row for the command line, one blank; the game gets the rest
  const run = ['/bin/sh', P.launch];
  const mac = process.platform === 'darwin';
  let steps;
  switch (term) {
    case 'kitty': {
      const bin = which('kitty') ?? (mac ? '/Applications/kitty.app/Contents/MacOS/kitty' : 'kitty');
      steps = [[bin, ['--title', TITLE, '-o', `font_size=${fontSize}`, '-o', 'remember_window_size=no', '-o', `initial_window_width=${cols}c`,
        '-o', `initial_window_height=${rows}c`, '-o', 'confirm_os_window_close=0', '-o', 'window_padding_width=0', ...run]]];
      break;
    }
    case 'ghostty': {
      const flags = [`--title=${TITLE}`, `--font-size=${fontSize}`, `--window-width=${cols}`, `--window-height=${rows}`, '--window-inherit-font-size=false',
        '--window-padding-x=0', '--window-padding-y=0', '--confirm-close-surface=false'];
      steps = mac ? [['open', ['-na', 'Ghostty.app', '--args', ...flags, '--window-save-state=never', '--quit-after-last-window-closed=true', '-e', ...run]]]
                  : [['ghostty', [...flags, '-e', ...run]]];
      break;
    }
    case 'gnome-terminal':
      // gnome-terminal has no absolute font size on the command line, only a zoom relative to your profile's font
      steps = [['gnome-terminal', ['--window', `--title=${TITLE}`, `--zoom=${(fontSize / 12).toFixed(2)}`, `--geometry=${cols}x${rows}`, '--', ...run]]];
      break;
    case 'iterm2': {
      const profile = { Profiles: [{ Name: 'gone-fishing', Guid: '6f0f1c0e-7b1e-4d53-9a7e-676f6e656669', 'Normal Font': `Menlo-Regular ${fontSize}`,
        Columns: cols, Rows: rows, 'Custom Command': 'Yes', Command: run.join(' ') }] };
      files.push([ITERM_PROFILE, JSON.stringify(profile, null, 2) + '\n', 0o600]);
      steps = [['sleep', ['1']], ['osascript', ['-e', 'tell application "iTerm2"', '-e', 'activate', '-e', 'create window with profile "gone-fishing"', '-e', 'end tell']]];
      break;
    }
    case 'terminal':
      steps = [['osascript', ['-e', 'tell application "Terminal"', '-e', 'activate', '-e', `set t to do script ${JSON.stringify(run.join(' '))}`,
        '-e', `set font size of t to ${fontSize}`, '-e', `set number of columns of t to ${cols}`, '-e', `set number of rows of t to ${rows}`,
        '-e', `set custom title of t to ${JSON.stringify(TITLE)}`, '-e', 'end tell']]];
      break;
    default: throw new Error(`unknown terminal "${term}" (choose: ghostty, kitty, gnome-terminal, iterm2, terminal, here)`);
  }
  return { files, steps };
}

export function describe({ files, steps }) {
  return [...files.map(([f]) => `write ${f}`), ...steps.map(([c, a]) => [c, ...a].map((x) => (/^[\w@%+=:,./-]+$/.test(x) ? x : sq(x))).join(' '))].join('\n');
}

/** Open the window. Resolves to null on success, or to a reason why it could not. */
export async function launch(term, opts) {
  let p;
  try { p = plan(term, opts); } catch (e) { return e.message; }
  ensureHome();
  for (const [file, text, mode] of p.files) {
    try { mkdirSync(join(file, '..'), { recursive: true }); writeFileSync(file, text, { mode }); chmodSync(file, mode); }
    catch (e) { return `could not write ${file}: ${e.message}`; }
  }
  for (let i = 0; i < p.steps.length; i++) {
    const [cmd, args] = p.steps[i], last = i === p.steps.length - 1;
    if (last && cmd !== 'osascript' && cmd !== 'open') {
      // the terminal program itself: start it detached, wait a moment for a spawn error, and leave
      const err = await new Promise((resolve) => {
        let child;
        try { child = spawn(cmd, args, { detached: true, stdio: 'ignore' }); } catch (e) { return resolve(e.message); }
        child.once('error', (e) => resolve(e.message));
        child.once('spawn', () => { child.unref(); setTimeout(() => resolve(null), 250); });
      });
      if (err) return `${cmd}: ${err}`;
    } else {
      const r = spawnSync(cmd, args, { encoding: 'utf8' });
      if (r.error) return `${cmd}: ${r.error.message}`;
      if (r.status !== 0) return `${cmd} failed: ${(r.stderr || '').trim().slice(0, 300)}`;
    }
  }
  return null;
}
