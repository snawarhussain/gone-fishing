// Loads the WebAssembly engine and wraps its exports.
// The engine is sandboxed: the only thing this file hands it is a source of random bytes.
import { readFileSync } from 'node:fs';
import { randomFillSync } from 'node:crypto';
import { fileURLToPath } from 'node:url';

export const WASM_PATH = fileURLToPath(new URL('../engine/gone-fishing.wasm', import.meta.url));

export const OPT = {
  style: 1, ramp: 2, truecolor: 3, idle: 4, hour: 5, timemode: 6, weather: 7, place: 8, unlock: 9, coins: 10,
  perf: 11, scale: 12, wallHour: 13, fps: 14, perfUs: 15, perfBytes: 16, hintConnect: 17, rowOffset: 18, inline: 19,
};
export const GET = { quit: 1, saveDirty: 2, style: 3, ramp: 4, state: 5, caught: 6, coins: 7, scale: 8, waterline: 9, lureDepth: 10, idle: 11 };
export const KEY = { up: 1000, down: 1001, left: 1002, right: 1003, backtab: 1004, esc: 27, enter: 13, tab: 9 };
export const STYLES = ['pixel', 'quad', 'dither', 'dots', 'ascii'];
export const PALETTES = ['natural', 'dusk', 'ice', 'moss', 'ink', 'amber', 'phosphor'];
export const WEATHER = ['clear', 'cloudy', 'rain', 'mist'];
export const AGENT_STATE = { work: 0, wait: 1, done: 2, error: 3, idle: 4 };

export function loadEngine(wasmPath = WASM_PATH) {
  const mod = new WebAssembly.Module(readFileSync(wasmPath));
  let mem;
  const imports = {};
  for (const imp of WebAssembly.Module.imports(mod)) {
    if (imp.kind !== 'function') throw new Error(`unexpected engine import ${imp.module}.${imp.name}`);
    imports[imp.module] ??= {};
    imports[imp.module][imp.name] =
      imp.module === 'wasi_snapshot_preview1' && imp.name === 'random_get'
        ? (ptr, len) => { randomFillSync(new Uint8Array(mem.buffer, ptr, len)); return 0; }
        : () => 52; // ENOSYS: the engine is given no files, clocks, network or processes
  }
  const x = new WebAssembly.Instance(mod, imports).exports;
  mem = x.memory;
  x._initialize?.();
  const enc = new TextEncoder(), dec = new TextDecoder();
  const put = (off, s, cap) => {
    const u = new Uint8Array(mem.buffer, x.gf_scratch() + off, cap);
    u.fill(0);
    u.set(enc.encode(String(s ?? '')).subarray(0, cap - 1));
  };
  return {
    init: (seed) => x.gf_init(seed | 0),
    set: (key, v) => x.gf_set(key, v | 0),
    get: (key) => x.gf_get(key),
    key: (code) => x.gf_key(code | 0),
    resize: (cols, rows) => x.gf_resize(cols | 0, rows | 0),
    /** Advance by dtMs and encode a frame. Returns a view into engine memory: use it before the next call. */
    frame(dtMs) {
      const n = x.gf_frame(dtMs | 0);
      return n > 0 ? new Uint8Array(mem.buffer, x.gf_out(), n) : null;
    },
    load(text) { put(0, text, 8192); x.gf_load(); },
    save() {
      const u = new Uint8Array(mem.buffer, x.gf_save(), 6144);
      const n = u.indexOf(0);
      return dec.decode(u.subarray(0, n < 0 ? 0 : n));
    },
    /** kind: 0 Claude Code, 1 Codex, 2 other; kind < 0 clears the slot. */
    agent(slot, kind, state, secs, proj, text) {
      if (kind < 0) return x.gf_agent(slot, -1, 0, 0);
      put(0, proj, 256); put(256, text, 256);
      x.gf_agent(slot, kind, state, Math.max(0, secs | 0));
    },
    agentEvent: (slot, type) => x.gf_agent_event(slot, type),
    /** This session so far: { place, fish, coins, catches: [{ name, cm, isNew }] } */
    report() {
      const u = new Uint8Array(mem.buffer, x.gf_report(), 1400);
      const [place, fish, coins, list = ''] = dec.decode(u.subarray(0, Math.max(0, u.indexOf(0)))).split('|');
      const catches = list.split(';').filter(Boolean).map((c) => { const [name, cm, isNew] = c.split(':'); return { name, cm: Number(cm), isNew: isNew === '1' }; });
      return { place, fish: Number(fish), coins: Number(coins), catches };
    },
  };
}
