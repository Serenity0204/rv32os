#!/bin/bash

# Bare-metal ISA tests: assembles tests/isa/*.S, runs each with ./rv32os -raw, exit code 0 = pass
# tests/isa/<name>.in, when present, is the test's stdin (UART input), otherwise /dev/null
# tests/isa/<name>.cores, when present, is the number of harts (-cores), otherwise 1
# every test runs with 8 MB of RAM (access_fault checks the RAM end)
# Usage: bash scripts/run_isa_tests.sh [name ...]   (default: all tests)

cd "$(dirname "$0")/.." || exit 1

BIN=./rv32os
OUT_DIR=build/isa
RISCV_PREFIX="${RISCV_PREFIX:-riscv64-unknown-elf-}"
CC="${RISCV_PREFIX}gcc"
# gcc 10 still has the CSR instructions in rv32ima (no separate zicsr)
CFLAGS="-march=rv32ima -mabi=ilp32 -nostdlib -nostartfiles -mno-relax -Itests/isa -T tests/isa/link.ld"

if [ ! -x "$BIN" ]; then
    echo "Error: $BIN not found, run bash build.sh first"
    exit 1
fi
mkdir -p "$OUT_DIR"

PASSED=0
FAILED=0
FAILED_NAMES=""
SELECTED=" $* "

for src in tests/isa/*.S; do
    name=$(basename "$src" .S)
    if [ "$SELECTED" != "  " ] && [[ "$SELECTED" != *" $name "* ]]; then continue; fi

    elf="$OUT_DIR/$name.elf"
    if ! $CC $CFLAGS "$src" -o "$elf"; then
        echo "FAIL $name: assembling failed"
        FAILED=$((FAILED + 1))
        FAILED_NAMES="$FAILED_NAMES $name"
        continue
    fi

    input="tests/isa/$name.in"
    [ -f "$input" ] || input=/dev/null
    cores=""
    [ -f "tests/isa/$name.cores" ] && cores="-cores $(cat "tests/isa/$name.cores")"
    timeout 10 $BIN -raw "$elf" $cores -ram 8 < "$input"
    status=$?
    if [ $status -eq 0 ]; then
        echo "PASS $name"
        PASSED=$((PASSED + 1))
    else
        if [ $status -eq 124 ]; then echo "FAIL $name: timed out"; else echo "FAIL $name: check $status"; fi
        FAILED=$((FAILED + 1))
        FAILED_NAMES="$FAILED_NAMES $name"
    fi
done

echo "--------------------------------------------"
echo "$PASSED passed, $FAILED failed"
if [ $FAILED -ne 0 ]; then
    echo "Failed:$FAILED_NAMES"
    exit 1
fi
exit 0
