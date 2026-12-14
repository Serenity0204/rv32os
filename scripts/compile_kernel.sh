#!/bin/bash

# Freestanding check of the kernel: compiles every kernel and klib .cpp with the RISC-V cross compiler
# into a temp dir (object files only, nothing is linked yet). Fails on any error or warning.
# Usage: bash scripts/compile_kernel.sh --check
#
# Kernel sources: RV32UMOS.cpp and the dirs below, plus klib/. The include path has no rv32vm/,
# so a kernel file that reaches for a simulator header fails here.
# Host-only files are skipped: they are named Host*.cpp (kernel/arch/HostTrapGlue.cpp stands in for
# trap.S while the kernel still runs on the host) and are also wrapped in a whole-file #ifndef __riscv.
# Host branches inside hal/*.cpp sit behind #ifndef __riscv and compile to nothing here.

cd "$(dirname "$0")/.." || exit 1

if [ "$1" != "--check" ]; then
    echo "Usage: bash scripts/compile_kernel.sh --check"
    exit 1
fi

CXX=riscv64-unknown-elf-g++
if ! command -v $CXX > /dev/null; then
    echo "Error: $CXX not found"
    exit 1
fi

KERNEL_DIRS="common disk filesystem hal kernel kernel/arch klib memory process scheduler sync syscall thread"
CXXFLAGS="-std=c++17 -march=rv32im -mabi=ilp32 -ffreestanding -nostdlib -fno-exceptions -fno-rtti -fno-threadsafe-statics -Wall -Wextra -O2"

INCLUDES=""
for dir in $KERNEL_DIRS; do INCLUDES="$INCLUDES -I$dir"; done

SOURCES="RV32UMOS.cpp"
for dir in $KERNEL_DIRS; do
    for src in "$dir"/*.cpp; do
        [ -f "$src" ] || continue
        # host-only glue, see above
        case "$(basename "$src")" in Host*.cpp) continue ;; esac
        SOURCES="$SOURCES $src"
    done
done

OUT_DIR=$(mktemp -d "${TMPDIR:-/tmp}/rv32umos_kernel.XXXXXX")
trap 'rm -rf "$OUT_DIR"' EXIT

COUNT=0
FAILED=0
for src in $SOURCES; do
    obj="$OUT_DIR/$(echo "$src" | tr '/' '_').o"
    log="$OUT_DIR/compile.log"
    # warnings count as failures: the guest kernel must build clean
    if ! $CXX $CXXFLAGS $INCLUDES -c "$src" -o "$obj" > "$log" 2>&1 || [ -s "$log" ]; then
        echo "FAIL $src"
        cat "$log"
        FAILED=$((FAILED + 1))
    fi
    COUNT=$((COUNT + 1))
done

if [ $FAILED -ne 0 ]; then
    echo "$FAILED of $COUNT kernel sources failed the freestanding check"
    exit 1
fi
echo "OK: $COUNT kernel sources compile freestanding (rv32im, no errors, no warnings)"
