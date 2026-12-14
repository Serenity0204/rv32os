#!/bin/bash

# Bare-metal ISA tests: assembles every tests/isa/*.S, runs it with ./rv32umos -raw
# (M-mode at the ELF entry, no kernel) and checks the SysCon exit code: 0 = pass,
# anything else is the code of the failing CHECK.
# Builds only the tests, run `bash build.sh` first.
# Usage: bash scripts/run_isa_tests.sh [name ...]   (default: all tests)

cd "$(dirname "$0")/.." || exit 1

BIN=./rv32umos
OUT_DIR=build/isa
CC=riscv64-unknown-elf-gcc
# gcc 10 still has the CSR instructions in rv32im (no separate zicsr)
CFLAGS="-march=rv32im -mabi=ilp32 -nostdlib -nostartfiles -mno-relax -Itests/isa -T tests/isa/link.ld"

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

    timeout 10 $BIN -raw "$elf"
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
