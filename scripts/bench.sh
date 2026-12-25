#!/bin/bash

# Emulator benchmark and determinism harness. Builds nothing, run `bash build.sh` first.
# Usage: bash scripts/bench.sh                throughput table (guest instructions, wall time, MIPS)
#        bash scripts/bench.sh --golden DIR   save every regression test's output into DIR (and DIR/cores4)
#        bash scripts/bench.sh --check DIR    regenerate the outputs and diff them against DIR

cd "$(dirname "$0")/.." || exit 1

BIN=./rv32os
if [ ! -x "$BIN" ]; then
    echo "Error: $BIN not found, run bash build.sh first"
    exit 1
fi

# golden outputs: run_tests.sh at the default cores and at 4, saved per test
# doom is left out: it uses host time for game ticks, so its output varies between runs
make_outputs() {
    local dir="$1"
    mkdir -p "$dir/cores4"
    SAVE_OUTPUT_DIR="$dir" bash scripts/run_tests.sh > "$dir/.suite.log" 2>&1 || { echo "run_tests.sh failed:"; cat "$dir/.suite.log"; return 1; }
    SAVE_OUTPUT_DIR="$dir/cores4" CORES=4 bash scripts/run_tests.sh > "$dir/.suite4.log" 2>&1 || { echo "run_tests.sh (CORES=4) failed:"; cat "$dir/.suite4.log"; return 1; }
    rm -f "$dir/.suite.log" "$dir/.suite4.log" "$dir/doom.out" "$dir/cores4/doom.out"
}

case "$1" in
--golden)
    [ -z "$2" ] && { echo "Usage: bash scripts/bench.sh --golden DIR"; exit 1; }
    rm -rf "$2"
    make_outputs "$2" || exit 1
    echo "saved $(find "$2" -name '*.out' | wc -l) outputs in $2"
    exit 0
    ;;
--check)
    [ -z "$2" ] || [ ! -d "$2" ] && { echo "Usage: bash scripts/bench.sh --check DIR (DIR from --golden)"; exit 1; }
    TMP=$(mktemp -d "${TMPDIR:-/tmp}/rv32os_golden.XXXXXX")
    make_outputs "$TMP" || exit 1
    if diff -r "$2" "$TMP" > "$TMP.diff"; then
        echo "OK"
        rm -rf "$TMP" "$TMP.diff"
        exit 0
    fi
    echo "DIFFERENT (outputs in $TMP):"
    head -40 "$TMP.diff"
    exit 1
    ;;
"") ;;
*)
    echo "Usage: bash scripts/bench.sh [--golden DIR | --check DIR]"
    exit 1
    ;;
esac

echo "workload              instructions   wall s     MIPS"
bench() {
    local name="$1"
    shift
    local out start end insns
    out=$(mktemp "${TMPDIR:-/tmp}/rv32os_bench.XXXXXX")
    start=$(date +%s.%N)
    $BIN "$@" -nogui < /dev/null > "$out" 2>&1
    end=$(date +%s.%N)
    insns=$(awk '/^Total Instructions/ { print $NF }' "$out")
    rm -f "$out"
    awk -v n="$name" -v i="${insns:-0}" -v s="$start" -v e="$end" \
        'BEGIN { w = e - s; printf "%-20s %14d %8.2f %8.1f\n", n, i, w, i / w / 1e6 }'
}

[ -f programs/doom.elf ] && bench doom -ram 32 "programs/doom.elf -timedemo demo1 -exitafter 300"
bench test16 programs/test16.elf -ram 8
bench test2 programs/test2.elf
bench test20_cores4 programs/test20.elf -cores 4
