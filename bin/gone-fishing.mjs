#!/usr/bin/env node
// gone-fishing: a quiet fishing game for the terminal, to play while your coding agent works.
import { readFileSync, appendFileSync, statSync } from 'node:fs';
import { parseArgs, VALUE_FLAGS } from '../lib/args.mjs';

const argv = process.argv.slice(2);
const o = parseArgs(argv);
if (o.home) process.env.GONE_FISHING_HOME = o.home;       // must be set before lib/paths.mjs loads
const cmd = o._[0] ?? 'play';
const VERSION = JSON.parse(readFileSync(new URL('../package.json', import.meta.url), 'utf8')).version;

const HELP = `gone-fishing ${VERSION}: fish while your agent works

  gone-fishing                 open a small-font terminal window and play there
  gone-fishing --here          play in this terminal instead, below your prompt
  gone-fishing connect         show Claude Code and Codex activity in the game (adds hooks; see below)
  gone-fishing disconnect      remove those hooks again
  gone-fishing demo            feed the running game a pretend agent session, to see the status display
  gone-fishing status          print what the game currently knows about your agents

window    --terminal T   ghostty | kitty | gnome-terminal | iterm2 | terminal | here   (default: the one you are in)
          --grid CxR     picture size in cells (default 200x56)    --font-size N   (default 7)
          --rows N       rows the game takes (default: all but a few, so your prompt stays in view)
          --full         take the whole screen instead, like an editor does
          --print-launch show the command that would open the window, and do nothing
look      --style S      pixel | quad | dither | dots | ascii                     (TAB in game)
          --palette P    natural | dusk | ice | moss | ink | amber | phosphor       (P in game)
          --scale X      pixels per scene unit, 1.25 to 4.2 (default: fitted once to the first window; - and = in game)
          --256 / --truecolor   force the colour depth
world     --idle         start with auto-fishing on                                 (I in game)
          --time H  --freeze  --realtime     start hour; hold it; follow your clock
          --weather W    clear | cloudy | rain | mist        --place N   1-4, if unlocked
other     --fps N (30)   --bell (ring when an agent finishes or needs you)   --fresh (ignore and keep the save untouched)

connect   adds a small hook to ~/.claude/settings.json and ~/.codex/hooks.json. The hook appends one line per agent
          event to ~/.gone-fishing/events.jsonl, only while a game is open. Your prompts are never recorded.
          "gone-fishing connect claude" or "... codex" does just one. Originals are kept as *.before-gone-fishing.

keys      SPACE cast / reel / strike   arrows row   I auto   J journal   B shop   M travel   ? help   Q quit`;

if (o.help || cmd === 'help') { console.log(HELP); process.exit(0); }
if (o.version) { console.log(VERSION); process.exit(0); }

const WINDOW_ONLY = new Set(['here', 'window', 'terminal', 'font-size', 'grid', 'print-launch', 'home']);
function gameArgs() {                       // everything except the options that only concern the window
  const keep = [];
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (!a.startsWith('--')) { if (a !== 'play') keep.push(a); continue; }
    const name = a.slice(2).split('=')[0], takes = VALUE_FLAGS.has(name) && !a.includes('=');
    if (!WINDOW_ONLY.has(name)) { keep.push(a); if (takes) keep.push(argv[i + 1]); }
    if (takes) i++;
  }
  return keep;
}

switch (cmd) {
  case 'connect': case 'disconnect': {
    const h = await import('../lib/hooks.mjs');
    const which = o._[1];
    if (which && !h.TARGETS[which]) { console.error(`unknown agent "${which}" (claude or codex)`); process.exit(2); }
    console.log((cmd === 'connect' ? h.connect(which) : h.disconnect()).join('\n'));
    if (cmd === 'connect') console.log('\nTry it without an agent: start the game, then run "gone-fishing demo" in another terminal.');
    break;
  }
  case 'status': {
    const { P } = await import('../lib/paths.mjs');
    const { AgentFeed, NAMES } = await import('../lib/agents.mjs');
    const { hooksInstalled } = await import('../lib/hooks.mjs');
    const feed = new AgentFeed(P.events, { fromStart: true });
    feed.poll();
    console.log(`hooks installed: ${hooksInstalled() ? 'yes' : 'no (run: gone-fishing connect)'}`);
    let open = false;
    try { open = Date.now() - statSync(P.running).mtimeMs < 30000; } catch {}
    console.log(`game open: ${open ? 'yes' : 'no (events are only recorded while it is)'}`);
    if (!feed.sessions.size) console.log('no agent sessions seen');
    for (const s of feed.sessions.values()) console.log(`${NAMES[s.kind]}  ${s.proj || '?'}  ${['working', 'needs you', 'finished', 'error', 'idle'][s.state]}  ${s.detail}`);
    break;
  }
  case 'demo': {
    const { P } = await import('../lib/paths.mjs');
    let open = false;
    try { open = Date.now() - statSync(P.running).mtimeMs < 30000; } catch {}
    if (!open) { console.error('Start the game first (gone-fishing), then run this in another terminal.'); process.exit(1); }
    const sid = 'demo-' + Date.now();
    const ev = (ms, a, e, extra = {}) => [ms, { a, e, s: sid + a, cwd: a === 'claude' ? '/home/you/lake-notes' : '/home/you/webapp', d: '', m: '', n: '', sub: 0, ...extra }];
    const script = [
      ev(0, 'claude', 'SessionStart'), ev(600, 'claude', 'UserPromptSubmit'),
      ev(2000, 'codex', 'SessionStart'), ev(2400, 'codex', 'UserPromptSubmit'),
      ev(3500, 'claude', 'PreToolUse', { d: 'Read tides.md' }), ev(5200, 'codex', 'PreToolUse', { d: '$ npm run build' }),
      ev(7000, 'claude', 'PreToolUse', { d: 'Grep moon phase' }), ev(10000, 'claude', 'PreToolUse', { d: 'Edit tides.md' }),
      ev(13000, 'claude', 'PreToolUse', { d: 'Run the test suite' }),
      ev(16000, 'claude', 'Notification', { n: 'permission_prompt', m: 'Claude needs your permission to use Bash' }),
      ev(19000, 'codex', 'Stop', { m: 'Build passes; bundle is 212 kB.' }),
      ev(23000, 'claude', 'PreToolUse', { d: '$ git diff --stat' }), ev(27000, 'claude', 'PreToolUse', { d: 'Edit README.md' }),
      ev(31000, 'claude', 'Stop', { m: 'Updated the tide table and added two tests.' }),
    ];
    console.log('Playing a 31-second pretend session into the open game...');
    for (const [ms, e] of script) setTimeout(() => appendFileSync(P.events, JSON.stringify({ t: Date.now(), ...e }) + '\n', { mode: 0o600 }), ms);
    break;
  }
  case 'play': {
    const { pickTerminal, plan, describe, launch } = await import('../lib/window.mjs');
    const { runGame } = await import('../lib/host.mjs');
    const inWindow = o.here || process.env.GONE_FISHING_WINDOW;
    const term = inWindow && !o['print-launch'] ? 'here' : pickTerminal(o.terminal === 'here' ? null : o.terminal);
    if (term === 'here' || o.terminal === 'here') { runGame(o); break; }
    const [cols, rows] = String(o.grid ?? '200x56').split('x').map(Number);
    const opts = { cols: cols || 200, rows: rows || 56, fontSize: Number(o['font-size'] ?? 7) || 7, gameArgs: gameArgs() };
    if (o['print-launch']) { console.log(`# ${term}\n${describe(plan(term, opts))}`); break; }
    const err = await launch(term, opts);
    if (!err) { console.log(`gone fishing: opened a ${term} window (${opts.cols}x${opts.rows} cells, font ${opts.fontSize}). Use --here to play in this terminal.`); break; }
    console.error(`Could not open a ${term} window (${err}). Playing here instead; --terminal picks another.`);
    runGame(o);
    break;
  }
  default:
    console.error(`unknown command "${cmd}". Try: gone-fishing --help`);
    process.exit(2);
}
