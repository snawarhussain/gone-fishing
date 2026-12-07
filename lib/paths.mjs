// Everything the game keeps on disk lives in one folder: ~/.gone-fishing (override with GONE_FISHING_HOME).
import { homedir } from 'node:os';
import { join } from 'node:path';
import { mkdirSync } from 'node:fs';

export const HOME_DIR = process.env.GONE_FISHING_HOME || join(homedir(), '.gone-fishing');
export const P = {
  save: join(HOME_DIR, 'save.txt'),
  events: join(HOME_DIR, 'events.jsonl'),   // agent hook events, appended by relay.mjs
  running: join(HOME_DIR, 'running'),       // touched while a game is open; the relay records only then
  relay: join(HOME_DIR, 'relay.mjs'),
  launch: join(HOME_DIR, 'launch.sh'),
};
export function ensureHome() { mkdirSync(HOME_DIR, { recursive: true, mode: 0o700 }); }
