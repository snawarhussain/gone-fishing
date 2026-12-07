# gone-fishing

A quiet fishing game for your terminal, made to be played while your coding agent works.
Buoys on the lake show what Claude Code and Codex are doing: pulsing while they work,
blinking when they need you, green when they are done.

![six looks](docs/preview.png)

```sh
npx gone-fishing                              # once it is on npm
npx github:snawarhussain/gone-fishing         # straight from this repository
```

Needs Node 18 or newer. No dependencies, nothing to compile.

## The window

`gone-fishing` opens **a terminal window of its own**, with a small font, and plays there.
A terminal can only show more detail by using smaller cells, so the game brings a window instead of
touching the one you work in.

It is an ordinary terminal session, not an app window. You see the command that was run, the game draws in
the rows below it, and when you quit the rows are handed back and you are left at your shell prompt:

```
$ gone-fishing --idle
gone fishing  14 min at Pinewater Lake  3 fish  +42 coins
  Brown Trout 48 cm (new),  Roach 21 cm,  European Perch 30 cm
you@desk:~$ gone-fishing        <- type it again to keep playing, or just use the shell
```

With `--here` it does the same in the terminal you are in: your prompt and history stay in view above the
game, and nothing is erased. `--full` takes the whole screen instead, the way an editor does.

| Terminal | How the window is opened | Left behind |
|---|---|---|
| Ghostty | `ghostty --font-size=7 --window-width=200 --window-height=58 -e ...` (`open -na Ghostty.app --args ...` on macOS) | nothing |
| kitty | `kitty -o font_size=7 -o initial_window_width=200c ...` | nothing |
| GNOME Terminal | `gnome-terminal --window --zoom=0.58 --geometry=200x58 -- ...` | nothing |
| iTerm2 | a temporary dynamic profile plus `create window with profile` | the profile file is deleted when that window's shell ends |
| Terminal.app | AppleScript: `do script`, then font size, columns and rows of that tab | nothing |

It uses the terminal you are in when it knows how, otherwise one that is installed. Useful switches:

```sh
gone-fishing --here                    # play in this terminal instead, below your prompt
gone-fishing --here --rows 24          # ... in just 24 rows
gone-fishing --full                    # take the whole screen
gone-fishing --terminal kitty          # pick the terminal
gone-fishing --grid 240x66 --font-size 6
gone-fishing --print-launch            # show the exact command, run nothing
```

**The picture never rescales when you resize.** The pixel scale is chosen once, from the first window, and kept.
A bigger window shows more lake; a smaller one shows less, and the camera follows your lure down.
`-` and `=` change the scale on purpose.

## Your agents on the lake

```sh
gone-fishing connect        # once
gone-fishing demo           # with the game open: plays a pretend session so you can see it
gone-fishing disconnect     # undo
```

`connect` adds a hook to `~/.claude/settings.json` (Claude Code) and `~/.codex/hooks.json` (Codex).
Both agents call hooks with a small JSON description of what they are about to do. The hook runs
`~/.gone-fishing/relay.mjs`, which appends one line to `~/.gone-fishing/events.jsonl`, and the game reads that file.

- It records: the event name, session id, project folder, a short description of the tool call
  (`Edit epg.py`, `$ npm test`), and the first line of the agent's closing message (160 characters at most).
  The game shows that as a gist of one short sentence, with the number of steps and the time taken.
- It never records your prompts, file contents, or tool output.
- It records only while a game is open, prints nothing, always exits 0 and runs in the background,
  so it cannot block or change what the agent does.
- Your original settings are kept as `settings.json.before-gone-fishing`; `disconnect` removes exactly the added entries.
- Codex skips new hooks until you approve them: open `/hooks` in Codex after `connect`.

In the game each agent session gets a buoy and a status line:

| Lamp | Meaning |
|---|---|
| slow pulse in the agent's colour | working; the line shows the current step and elapsed time |
| fast gold blink | needs you (a permission prompt) |
| steady green, with a flare and a bark from the dog | finished; the line shows how long it took |

The window title carries the same headline, so you can read it from the taskbar. `--bell` also rings the terminal bell.

## Playing

`SPACE` casts (once to swing, again to release), reels and twitches the lure in the water, strikes on a bite and
reels in a fight. Fish keep to their own depths and hours, and you can see them, so cast to where they are.
In a fight, reel while the fish rests and ease off when it runs. `I` hands the rod to the angler (auto-fishing).

| Key | |
|---|---|
| arrows / `A` `D` | row the boat |
| `R` / `ESC` | reel all the way in |
| `I` | auto-fishing on or off |
| `J` `B` `M` | journal, tackle shop, travel |
| `TAB` / `V`, `P` | look (pixel, quad, dither, dots, ascii), palette |
| `-` `=` | pixel scale |
| `T` `[` `]` `W` | clock mode, scrub time, weather |
| `F` | frame time and bytes per frame |
| `?` `Q` | help, quit (progress is saved) |

Four places, 36 species, four gear tracks. `gone-fishing --help` lists every option.

## What it can touch

- The game engine is C compiled to WebAssembly (`engine/gone-fishing.wasm`, built from `src/`). It imports exactly
  one function from the host, a source of random bytes. It has no access to files, the network, the clock or processes.
- The Node host (`lib/` and `bin/`, about 800 lines, no npm dependencies) reads the keyboard, writes frames, keeps the save in
  `~/.gone-fishing/save.txt`, reads `events.jsonl`, and starts one terminal window.
- Agent settings are edited only by `gone-fishing connect` and `disconnect`.

## Building from source

```sh
pip install ziglang     # or install zig; it brings clang and a WASI libc
./build.sh              # src/*.c -> engine/gone-fishing.wasm
npm test
```

`test/fuzz.c` drives the same engine natively under AddressSanitizer with random window sizes, keys and agent updates.
`tools/shot.mjs` records the exact byte stream of a headless run and `tools/vt2png.py` replays it into a picture.

## Status

Developed and tested on Linux in a pseudo-terminal: gameplay, resizing, the hook installer, the relay and the status display.
The window launchers were written from each terminal's documentation and have not yet been run against real
Ghostty, kitty, GNOME Terminal, iTerm2 or Terminal.app windows; `--print-launch` shows what they do, and `--here` always works.
The hook format follows the Claude Code and Codex hook references as of December 2026.

MIT licence.
