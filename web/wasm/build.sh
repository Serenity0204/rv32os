#!/bin/bash

# builds web/src/generated/rv32os.{mjs,wasm} with the pinned Emscripten
set -euo pipefail

WEB_DIR="$(cd "$(dirname "$0")/.." && pwd)"
ROOT="$(cd "$WEB_DIR/.." && pwd)"
WANT="$(tr -d '[:space:]' < "$WEB_DIR/wasm/EMSDK_VERSION")"

if [ -z "${EMSDK:-}" ] || ! command -v emcc > /dev/null 2>&1; then
    # shellcheck disable=SC1091
    source "$HOME/emsdk/emsdk_env.sh" > /dev/null 2>&1
fi
HAVE="$(emcc --version | head -n1 | grep -oE '[0-9]+\.[0-9]+\.[0-9]+' | head -n1)"
if [ "$HAVE" != "$WANT" ]; then
    echo "Error: emcc $HAVE found, web/wasm/EMSDK_VERSION pins $WANT"
    exit 1
fi

OUT="$WEB_DIR/src/generated"
mkdir -p "$OUT"

EXPORTS='["_malloc","_free","_web_reset","_web_load_disk","_web_boot","_web_run","_web_sleep_ms","_web_push_input","_web_input_eof","_web_output_ptr","_web_output_len","_web_output_clear","_web_channel_ptr","_web_channel_len","_web_machine_summary","_web_exit_report_ptr","_web_exit_report_len","_web_instret","_web_kernel_instret","_web_num_harts","_web_hart_instret","_web_hart_kernel_instret","_web_hart_state","_web_hart_asid","_web_mtime","_web_exit_code","_web_last_error","_web_fb_frames","_web_fb_ptr","_web_fb_width","_web_fb_height","_web_key_push"]'

em++ -O3 -flto -DNDEBUG -std=c++17 -fwasm-exceptions -Wall -Wextra \
    -I"$ROOT/rv32vm" -I"$ROOT/rv32vm/devices" -I"$ROOT/platform" -I"$ROOT/tools" -I"$WEB_DIR/wasm" \
    "$ROOT"/rv32vm/*.cpp "$ROOT"/rv32vm/devices/*.cpp "$ROOT/tools/DeviceTree.cpp" "$ROOT/tools/DiskImage.cpp" "$WEB_DIR"/wasm/*.cpp \
    -o "$OUT/rv32os.mjs" \
    -sMODULARIZE -sEXPORT_ES6 -sEXPORT_NAME=createRv32os -sENVIRONMENT=worker,node \
    -sINITIAL_MEMORY=64MB -sALLOW_MEMORY_GROWTH \
    -sEXPORTED_FUNCTIONS="$EXPORTS" -sEXPORTED_RUNTIME_METHODS='["HEAPU8"]' \
    -Wl,--wrap=poll -Wl,--wrap=read -Wl,--wrap=write

ls -l "$OUT/rv32os.mjs" "$OUT/rv32os.wasm"
