#!/bin/bash

# Fetches the Doom sources (doomgeneric, pinned) and the shareware WAD. Safe to rerun.
# DOOM_WAD=/path/to/doom1.wad uses a local WAD instead of downloading it.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC_DIR="$ROOT/third_party/doomgeneric"
WAD="$ROOT/build/doom1.wad"
COMMIT=e257a09527062bfb986b6e5e0780839b6cbd5b71
WAD_URL=https://raw.githubusercontent.com/Daivuk/PureDOOM/master/doom1.wad
WAD_SHA256=1d7d43be501e67d927e415e0b8f3e29c3bf33075e859721816f652a526cac771

if [ "$(git -C "$SRC_DIR" rev-parse HEAD 2> /dev/null || true)" != "$COMMIT" ]; then
    rm -rf "$SRC_DIR"
    mkdir -p "$SRC_DIR"
    git -C "$SRC_DIR" init -q
    git -C "$SRC_DIR" remote add origin https://github.com/ozkl/doomgeneric
    git -C "$SRC_DIR" fetch -q --depth 1 origin "$COMMIT"
    git -C "$SRC_DIR" checkout -q FETCH_HEAD
fi

mkdir -p "$ROOT/build"
if [ -n "${DOOM_WAD-}" ]; then
    cp "$DOOM_WAD" "$WAD"
elif ! { [ -f "$WAD" ] && [ "$(sha256sum "$WAD" | cut -d' ' -f1)" == "$WAD_SHA256" ]; }; then
    curl -fsSL "$WAD_URL" -o "$WAD"
    if [ "$(sha256sum "$WAD" | cut -d' ' -f1)" != "$WAD_SHA256" ]; then
        rm -f "$WAD"
        echo "doom1.wad: sha256 mismatch" >&2
        exit 1
    fi
fi
echo "doom: sources in third_party/doomgeneric, WAD in build/doom1.wad"
