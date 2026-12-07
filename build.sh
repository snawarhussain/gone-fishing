#!/bin/sh
# Builds engine/gone-fishing.wasm from src/*.c.
# Needs zig (https://ziglang.org, or: pip install ziglang) for its bundled clang and WASI libc.
set -e
cd "$(dirname "$0")"
ZIG=${ZIG:-zig}
command -v "$ZIG" >/dev/null 2>&1 || ZIG="python3 -m ziglang"
cat src/[0-9]*.c > engine/engine.c
$ZIG cc --target=wasm32-wasi -O2 -mexec-model=reactor -Wall -Wextra \
    -Wl,--strip-all -o engine/gone-fishing.wasm engine/engine.c
ls -l engine/gone-fishing.wasm | awk '{print "built", $9, $5, "bytes"}'
