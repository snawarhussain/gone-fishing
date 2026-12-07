// npm test: runs the engine headless, and checks the agent feed and the hook installer against temp folders.
import assert from 'node:assert/strict';
import { mkdtempSync, mkdirSync, writeFileSync, readFileSync, existsSync, appendFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';

const tmp = mkdtempSync(join(tmpdir(), 'gone-fishing-test-'));
process.env.GONE_FISHING_HOME = join(tmp, 'home');
process.env.CLAUDE_CONFIG_DIR = join(tmp, 'claude');
process.env.CODEX_HOME = join(tmp, 'codex');
mkdirSync(process.env.GONE_FISHING_HOME); mkdirSync(process.env.CLAUDE_CONFIG_DIR); mkdirSync(process.env.CODEX_HOME);

const { loadEngine, OPT, GET, KEY, STYLES, AGENT_STATE } = await import('../lib/engine.mjs');
const { AgentFeed, gist } = await import('../lib/agents.mjs');
const hooks = await import('../lib/hooks.mjs');
const { P } = await import('../lib/paths.mjs');
let n = 0;
const ok = (name) => console.log(`ok ${++n} ${name}`);

// --- engine: every look renders, at several window sizes, and the scale never follows the window
{
  const eng = loadEngine();
  eng.init(42);
  eng.set(OPT.idle, 1);
  eng.resize(200, 56);
  const scale = eng.get(GET.scale);
  let total = 0;
  for (const [c, r] of [[200, 56], [110, 30], [60, 16], [300, 90], [40, 12]]) {
    eng.resize(c, r);
    for (let s = 0; s < STYLES.length; s++) {
      eng.set(OPT.style, s);
      for (let f = 0; f < 40; f++) { const out = eng.frame(33); assert.ok(out && out.length > 16); total += out.length; }
    }
    assert.equal(eng.get(GET.scale), scale, 'resizing must not change the pixel scale');
  }
  assert.ok(Buffer.from(eng.frame(33)).toString('latin1').startsWith('\x1b[?2026h'));
  ok(`engine renders 5 looks at 5 sizes (${(total / 1e6).toFixed(1)} MB of frames), scale stays ${scale / 100}`);
}

// --- engine: 4 simulated minutes of auto-fishing catch something; the save round-trips
{
  const eng = loadEngine();
  eng.init(3);
  eng.set(OPT.idle, 1); eng.set(OPT.hour, 800);
  eng.resize(160, 48);
  for (let f = 0; f < 7200; f++) eng.frame(33);
  const caught = eng.get(GET.caught), coins = eng.get(GET.coins);
  assert.ok(caught >= 1, 'auto-fishing should land at least one fish in four minutes');
  const rep = eng.report();
  assert.equal(rep.fish, caught); assert.equal(rep.catches.length, caught); assert.ok(rep.catches[0].name.length > 2 && rep.catches[0].cm > 5 && rep.place === 'Pinewater Lake');
  const text = eng.save();
  assert.match(text, /^gone-fishing 1\ncoins \d+/);
  const eng2 = loadEngine();
  eng2.init(1); eng2.load(text); eng2.resize(100, 30);
  assert.equal(eng2.get(GET.coins), coins);
  ok(`auto-fishing caught ${caught} fish for ${coins} coins; save round-trips`);
}

// --- engine: keys, panels, agents with hostile strings
{
  const eng = loadEngine();
  eng.init(9);
  eng.resize(120, 36);
  for (const k of [32, 32, KEY.left, KEY.right, 'j'.charCodeAt(0), KEY.down, KEY.esc, 'b'.charCodeAt(0), KEY.enter, KEY.esc, 'm'.charCodeAt(0), KEY.esc, KEY.tab, 'p'.charCodeAt(0), '-'.charCodeAt(0), '='.charCodeAt(0)]) {
    eng.key(k);
    for (let f = 0; f < 6; f++) eng.frame(33);
  }
  eng.agent(0, 0, AGENT_STATE.work, 75, 'proj\x1b[31mé', '\x07'.repeat(600));
  eng.agent(1, 1, AGENT_STATE.wait, 5, 'x'.repeat(900), 'approve: rm -rf /');
  eng.agentEvent(0, 1); eng.agentEvent(1, 2); eng.agentEvent(2, 3); eng.agentEvent(7, 1);
  const out = Buffer.from(eng.frame(33)).toString('utf8');
  assert.ok(out.includes('Claude Code') && out.includes('Codex'));
  assert.ok(!out.includes('\x07') && !out.includes('\x1b[31m'), 'agent text must not carry control characters to the terminal');
  eng.agent(0, -1); eng.agent(1, -1);
  eng.key('q'.charCodeAt(0));
  assert.equal(eng.get(GET.quit), 1);
  ok('keys, panels and agent status lines; control characters are stripped');
}

// --- agent feed: a session goes working -> needs you -> working -> finished
{
  const file = join(tmp, 'events.jsonl');
  const feed = new AgentFeed(file, { fromStart: true });
  const t0 = 1_000_000;
  const put = (ms, e, x = {}) => appendFileSync(file, JSON.stringify({ t: t0 + ms, a: 'claude', e, s: 's1', cwd: '/w/lake', d: '', m: '', n: '', sub: 0, ...x }) + '\n');
  put(0, 'SessionStart'); put(1000, 'UserPromptSubmit'); put(4000, 'PreToolUse', { d: 'Edit a.c' });
  assert.deepEqual(feed.poll(t0 + 5000), []);
  assert.deepEqual(feed.view(0, t0 + 61000), { kind: 0, state: AGENT_STATE.work, secs: 60, proj: 'lake', text: 'Edit a.c' });
  put(70000, 'Notification', { n: 'permission_prompt', m: 'Claude needs your permission to use Bash' });
  assert.deepEqual(feed.poll(t0 + 70500).map((f) => [f.slot, f.type]), [[0, 2]]);
  assert.equal(feed.view(0, t0 + 70500).state, AGENT_STATE.wait);
  put(80000, 'PreToolUse', { d: '$ make' }); put(81000, 'Stop', { sub: 1 });       // a subagent stopping is not the end
  assert.deepEqual(feed.poll(t0 + 82000), []);
  assert.equal(feed.view(0, t0 + 82000).secs, 81, 'time spent waiting for approval counts toward the turn');
  put(121000, 'Stop', { m: 'All done.' });
  assert.deepEqual(feed.poll(t0 + 122000).map((f) => [f.slot, f.type]), [[0, 1]]);
  assert.deepEqual(feed.view(0, t0 + 999000), { kind: 0, state: AGENT_STATE.done, secs: 120, proj: 'lake', text: '2 steps: All done.' });
  // long, marked-up closing messages are boiled down to one short plain line
  assert.equal(gist('* Slew limit is unusable: `max_slew_rate = 134e-3` is labelled mT/m/ms, but the trapezoids ramp 11.2 mT/m in 100 \u00b5s, which is 112.'),
    'Slew limit is unusable: max_slew_rate = 134e-3 is labelled...');
  assert.equal(gist('## Done\n\nI **fixed** the [parser](http://x.y) and added tests. More text follows here.'), 'Done I fixed the parser and added tests.');
  assert.equal(gist('caf\u00e9 \u2192 100 \u00b5s \u2026'), 'cafe -> 100 us ...');
  appendFileSync(file, 'not json\n');                                               // junk lines are skipped
  const end = JSON.stringify({ t: t0 + 130000, a: 'claude', e: 'SessionEnd', s: 's1' }) + '\n';
  appendFileSync(file, end.slice(0, 20));                                            // half a line: wait for the rest
  feed.poll(t0 + 130500);
  assert.notEqual(feed.view(0), null);
  appendFileSync(file, end.slice(20));
  feed.poll(t0 + 131000);
  assert.equal(feed.view(0), null);
  // four sessions, three buoys: the one that needs you takes a buoy from a finished one
  for (const s of ['a', 'b', 'c']) appendFileSync(file, '\n' + JSON.stringify({ t: t0 + 140000, a: 'codex', e: 'Stop', s, cwd: '/w/' + s }) + '\n');
  feed.poll(t0 + 141000);
  appendFileSync(file, JSON.stringify({ t: t0 + 142000, a: 'claude', e: 'PermissionRequest', s: 'd', cwd: '/w/d', d: '$ rm x' }) + '\n');
  const f = feed.poll(t0 + 143000);
  assert.equal(f.length, 1); assert.equal(feed.view(f[0].slot).state, AGENT_STATE.wait);
  ok('agent feed follows a session, survives junk and split lines, and gives buoys to the most urgent sessions');
}

// --- hooks: connect keeps what was there, disconnect removes exactly ours; the relay records only while a game is open
{
  const cfile = join(process.env.CLAUDE_CONFIG_DIR, 'settings.json');
  const mine = { model: 'opus', hooks: { Stop: [{ hooks: [{ type: 'command', command: 'say done' }] }], PreToolUse: [{ matcher: 'Bash', hooks: [{ type: 'command', command: './check.sh' }] }] } };
  writeFileSync(cfile, JSON.stringify(mine, null, 2));
  hooks.connect();
  hooks.connect();                                                                   // twice must not duplicate
  const after = JSON.parse(readFileSync(cfile, 'utf8'));
  assert.equal(after.model, 'opus');
  assert.equal(after.hooks.Stop.length, 2);
  assert.equal(after.hooks.PreToolUse[0].hooks[0].command, './check.sh');
  assert.equal(JSON.stringify(after).split('relay.mjs').length - 1, 6);
  assert.ok(existsSync(cfile + '.before-gone-fishing') && existsSync(join(process.env.CODEX_HOME, 'hooks.json')) && hooks.hooksInstalled());
  // run the installed relay the way an agent would
  const cmd = after.hooks.Stop[1].hooks[0].command;
  const hookInput = JSON.stringify({ session_id: 'abc', cwd: '/w/lake', hook_event_name: 'PreToolUse', tool_name: 'Bash', tool_input: { command: 'npm   test\n--watch' }, prompt: 'SECRET PROMPT' });
  const stopInput = JSON.stringify({ session_id: 'abc', cwd: '/w/lake', hook_event_name: 'Stop', last_assistant_message: '```\ncode first\n```\n---\n\n* The **real** first line.\n* second bullet' });
  let r = spawnSync(cmd, { shell: true, input: hookInput, encoding: 'utf8' });
  assert.equal(r.status, 0); assert.equal(r.stdout + r.stderr, '');
  assert.ok(!existsSync(P.events), 'nothing is recorded when no game is open');
  writeFileSync(P.running, '');
  r = spawnSync(cmd, { shell: true, input: hookInput, encoding: 'utf8' });
  assert.equal(r.status, 0); assert.equal(r.stdout + r.stderr, '');
  spawnSync(cmd, { shell: true, input: 'garbage{', encoding: 'utf8' });
  spawnSync(cmd, { shell: true, input: stopInput, encoding: 'utf8' });
  const lines = readFileSync(P.events, 'utf8').trim().split('\n');
  assert.equal(lines.length, 2);
  assert.equal(JSON.parse(lines[1]).m, '* The **real** first line.', 'the relay sends the first line that says something');
  const ev = JSON.parse(lines[0]);
  assert.deepEqual([ev.a, ev.e, ev.s, ev.d], ['claude', 'PreToolUse', 'abc', '$ npm test --watch']);
  assert.ok(!lines[0].includes('SECRET'), 'prompts are never written');
  hooks.disconnect();
  assert.deepEqual(JSON.parse(readFileSync(cfile, 'utf8')), mine, 'disconnect restores the settings exactly');
  assert.ok(!existsSync(join(process.env.CODEX_HOME, 'hooks.json')) && !existsSync(P.relay) && !hooks.hooksInstalled());
  ok('connect / relay / disconnect leave other settings untouched and record no prompts');
}

rmSync(tmp, { recursive: true, force: true });
console.log(`all ${n} checks passed`);
