// Command-line options shared by the game and the test tools.
import { OPT, STYLES, PALETTES, WEATHER } from './engine.mjs';

export const VALUE_FLAGS = new Set(['style', 'palette', 'time', 'weather', 'place', 'fps', 'scale', 'font-size', 'grid', 'terminal',
  'seed', 'coins', 'keys', 'keyrate', 'resize', 'home', 'rows']);

export function parseArgs(argv) {
  const o = { _: [] };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (!a.startsWith('--')) { o._.push(a); continue; }
    const [name, inline] = a.slice(2).split(/=(.*)/s);
    if (VALUE_FLAGS.has(name)) o[name] = inline ?? argv[++i];
    else o[name] = true;
  }
  return o;
}

/** Apply game options to a loaded engine. Returns an error string, or null. */
export function applyOptions(eng, o) {
  const pick = (list, v, what) => {
    const i = list.indexOf(String(v));
    if (i < 0) throw new Error(`unknown ${what} "${v}" (choose from: ${list.join(', ')})`);
    return i;
  };
  if (o.unlock) eng.set(OPT.unlock, 1);
  if (o.coins !== undefined) eng.set(OPT.coins, Number(o.coins));
  if (o.style !== undefined) eng.set(OPT.style, pick(STYLES, o.style, 'style'));
  if (o.palette !== undefined) eng.set(OPT.ramp, pick(PALETTES, o.palette, 'palette'));
  if (o['256']) eng.set(OPT.truecolor, 0);
  if (o.truecolor) eng.set(OPT.truecolor, 1);
  if (o.time !== undefined) eng.set(OPT.hour, Math.round(Number(o.time) * 100));
  if (o.freeze) eng.set(OPT.timemode, 2);
  if (o.realtime) eng.set(OPT.timemode, 1);
  if (o.weather !== undefined) eng.set(OPT.weather, pick(WEATHER, o.weather, 'weather'));
  if (o.place !== undefined) eng.set(OPT.place, Number(o.place) - 1);
  if (o.scale !== undefined) eng.set(OPT.scale, Math.round(Number(o.scale) * 100));
  if (o.idle) eng.set(OPT.idle, 1);
}
