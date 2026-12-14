#!/bin/bash

# Builds the guest kernel: compiles every kernel and klib .cpp plus kernel/arch/*.S with the RISC-V cross
# compiler (freestanding) and links them with kernel/arch/kernel.ld and libgcc into a bare-metal RV32 ELF.
# Fails on any error or warning, and on any undefined symbol left after linking.
# Usage: bash scripts/compile_kernel.sh [output.elf]   (default: build/kernel.elf)
#        bash scripts/compile_kernel.sh --check        (compile only, into a temp dir, nothing is linked)
#
# Kernel sources: RV32UMOS.cpp and the dirs below, plus klib/. The include path has no rv32vm/,
# so a kernel file that reaches for a simulator header fails here.

cd "$(dirname "$0")/.." || exit 1

CHECK_ONLY=0
OUTPUT="build/kernel.elf"
if [ "$1" == "--check" ]; then
    CHECK_ONLY=1
elif [ -n "$1" ]; then
    OUTPUT="$1"
fi

# RISCV_PREFIX selects the cross toolchain (default riscv64-unknown-elf-)
RISCV_PREFIX="${RISCV_PREFIX:-riscv64-unknown-elf-}"
CXX="${RISCV_PREFIX}g++"
CC="${RISCV_PREFIX}gcc"
LD="${RISCV_PREFIX}ld"
NM="${RISCV_PREFIX}nm"
if ! command -v $CXX > /dev/null; then
    echo "Error: $CXX not found"
    exit 1
fi

KERNEL_DIRS="common disk filesystem hal kernel kernel/arch klib memory process scheduler sync syscall thread"
ARCH_FLAGS="-march=rv32im -mabi=ilp32 -mno-relax"
CXXFLAGS="-std=c++17 $ARCH_FLAGS -ffreestanding -nostdlib -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-use-cxa-atexit -fno-asynchronous-unwind-tables -Wall -Wextra -O2"
# gcc 10 still has the CSR instructions in rv32im (no separate zicsr)
ASFLAGS="$ARCH_FLAGS -Wall"
LDFLAGS="-m elf32lriscv -T kernel/arch/kernel.ld -nostdlib"

# 64-bit division (__udivdi3/__umoddi3) for the 64-bit counters, resolved like scripts/compile.sh does
LIBGCC_FILE="$($CC -march=rv32im -mabi=ilp32 -print-libgcc-file-name)"

INCLUDES=""
for dir in $KERNEL_DIRS; do INCLUDES="$INCLUDES -I$dir"; done

SOURCES="RV32UMOS.cpp"
for dir in $KERNEL_DIRS; do
    for src in "$dir"/*.cpp "$dir"/*.S; do
        [ -f "$src" ] || continue
        SOURCES="$SOURCES $src"
    done
done

OUT_DIR=$(mktemp -d "${TMPDIR:-/tmp}/rv32umos_kernel.XXXXXX")
trap 'rm -rf "$OUT_DIR"' EXIT

# compile_one <src>: object and log in OUT_DIR; warnings count as failures, the guest kernel must build clean
compile_one() {
    local src="$1"
    local base
    base="$OUT_DIR/$(echo "$src" | tr '/' '_')"
    local status=0
    case "$src" in
    *.S) $CC $ASFLAGS $INCLUDES -c "$src" -o "$base.o" > "$base.log" 2>&1 || status=1 ;;
    *) $CXX $CXXFLAGS $INCLUDES -c "$src" -o "$base.o" > "$base.log" 2>&1 || status=1 ;;
    esac
    if [ $status -ne 0 ] || [ -s "$base.log" ]; then
        echo "FAIL $src"
        cat "$base.log"
        touch "$base.failed"
    fi
}

# every source in parallel
COUNT=0
for src in $SOURCES; do
    compile_one "$src" &
    COUNT=$((COUNT + 1))
done
wait

FAILED=$(ls "$OUT_DIR"/*.failed 2> /dev/null | wc -l)
if [ "$FAILED" -ne 0 ]; then
    echo "$FAILED of $COUNT kernel sources failed to compile freestanding"
    exit 1
fi
if [ $CHECK_ONLY -eq 1 ]; then
    echo "OK: $COUNT kernel sources compile freestanding (rv32im, no errors, no warnings)"
    exit 0
fi

# link: boot.S first is not needed, kernel.ld puts .text.init (_start) at the RAM base
OBJECTS=""
for src in $SOURCES; do OBJECTS="$OBJECTS $OUT_DIR/$(echo "$src" | tr '/' '_').o"; done
mkdir -p "$(dirname "$OUTPUT")"
if ! $LD $LDFLAGS $OBJECTS "$LIBGCC_FILE" -o "$OUTPUT.tmp"; then
    rm -f "$OUTPUT.tmp"
    echo "Error: linking the kernel failed"
    exit 1
fi

# a static link leaves nothing undefined, anything listed here would be a missing runtime function
UNDEFINED=$($NM -u "$OUTPUT.tmp")
if [ -n "$UNDEFINED" ]; then
    rm -f "$OUTPUT.tmp"
    echo "Error: undefined symbols in the kernel:"
    echo "$UNDEFINED"
    exit 1
fi

mv -f "$OUTPUT.tmp" "$OUTPUT"
echo "OK: $COUNT kernel sources linked into $OUTPUT"
