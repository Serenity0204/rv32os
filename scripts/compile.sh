#!/bin/bash

# 1. Check if a filename was provided
if [ -z "$1" ]; then
    echo "Usage: ./compile.sh <path/to/filename.c>"
    exit 1
fi

SOURCE_FILE="$1"

# Extract directory and base filename
DIR_NAME=$(dirname "$SOURCE_FILE")
BASE_NAME=$(basename "$SOURCE_FILE" .c)
INCLUDE_DIRS="-Iuser/lib -Iuser/programs"

# Construct full paths for output files
OUT_DIR="programs"
mkdir -p "$OUT_DIR"
OBJ_FILE="${OUT_DIR}/${BASE_NAME}.o"
ELF_FILE="${OUT_DIR}/${BASE_NAME}.elf"

# Lib related
LIB_DIR="user/lib"
START_SRC="${LIB_DIR}/start.S"
START_OBJ="${LIB_DIR}/start.o"
SYSCALL_SRC="${LIB_DIR}/syscall.c"
SYSCALL_OBJ="${LIB_DIR}/syscall.o"
STDIO_SRC="${LIB_DIR}/stdio.c"
STDIO_OBJ="${LIB_DIR}/stdio.o"
STDLIB_SRC="${LIB_DIR}/stdlib.c"
STDLIB_OBJ="${LIB_DIR}/stdlib.o"
STRING_SRC="${LIB_DIR}/string.c"
STRING_OBJ="${LIB_DIR}/string.o"
FILE_SRC="${LIB_DIR}/file.c"
FILE_OBJ="${LIB_DIR}/file.o"
CTYPE_SRC="${LIB_DIR}/ctype.c"
CTYPE_OBJ="${LIB_DIR}/ctype.o"
MATH_SRC="${LIB_DIR}/math.c"
MATH_OBJ="${LIB_DIR}/math.o"
SYNC_SRC="${LIB_DIR}/sync.c"
SYNC_OBJ="${LIB_DIR}/sync.o"

# Toolchain Variables
RISCV_PREFIX="${RISCV_PREFIX:-riscv64-unknown-elf-}"
CC="${RISCV_PREFIX}gcc"
LD="${RISCV_PREFIX}ld"

# libgcc for 64-bit arithmetic + soft-float (guest math + Doom FixedMul/Div).
# Resolved via the driver so it tracks the installed toolchain multilib.
# There is no rv32ima ilp32 multilib, rv32im is the same code.
LIBGCC_FILE="$($CC -march=rv32im -mabi=ilp32 -print-libgcc-file-name)"

# GCC private headers (stdarg.h for printf-style code; freestanding-safe).
GCCINC="$($CC -print-file-name=include)"
INCLUDE_DIRS="$INCLUDE_DIRS -I$GCCINC"

# Flags
CFLAGS="-march=rv32ima -mabi=ilp32 -c -nostdlib -nostdinc -fno-builtin -mno-relax"
# -S: the debug info of libgcc would triple every program, and the disk is small (doom leaves little of it)
LDFLAGS="-m elf32lriscv -T scripts/linker.ld -nostdlib -S"

echo "--- Building $SOURCE_FILE in directory: $DIR_NAME ---"
# Step 1: Compile Helpers (start.S, syscalls.c, stdio.c, stdlib.c, string/file/ctype/math)
LIB_HEADERS=$(ls ${LIB_DIR}/*.h ${LIB_DIR}/sys/*.h 2>/dev/null)
LIB_BUILT=0
compile_lib() {
    local src="$1"
    local obj="$2"
    local stale=0
    if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ]; then stale=1; fi
    for header in $LIB_HEADERS; do
        if [ "$header" -nt "$obj" ]; then stale=1; fi
    done
    if [ $stale -eq 0 ]; then return; fi

    # build into a temp file then rename: parallel make jobs share these objects
    local tmp="${obj}.$$.tmp"
    $CC $CFLAGS $INCLUDE_DIRS "$src" -o "$tmp"
    if [ $? -ne 0 ]; then rm -f "$tmp"; echo "Error: Compiling $src failed"; exit 1; fi
    mv -f "$tmp" "$obj"
    LIB_BUILT=1
}

echo "[1/4] Checking System Libs..."
compile_lib "$START_SRC" "$START_OBJ"
compile_lib "$SYSCALL_SRC" "$SYSCALL_OBJ"
compile_lib "$STDIO_SRC" "$STDIO_OBJ"
compile_lib "$STDLIB_SRC" "$STDLIB_OBJ"
compile_lib "$STRING_SRC" "$STRING_OBJ"
compile_lib "$FILE_SRC" "$FILE_OBJ"
compile_lib "$CTYPE_SRC" "$CTYPE_OBJ"
compile_lib "$MATH_SRC" "$MATH_OBJ"
compile_lib "$SYNC_SRC" "$SYNC_OBJ"
if [ $LIB_BUILT -eq 1 ]; then echo "      System Libs compiled."; else echo "      System Libs up to date."; fi


# Step 2: Compile to Object file
echo "[2/4] Compiling..."
$CC $CFLAGS $INCLUDE_DIRS "$SOURCE_FILE" -o "$OBJ_FILE"
if [ $? -ne 0 ]; then echo "Error: Compilation failed"; exit 1; fi

# Step 3: Link to ELF
echo "[3/4] Linking..."
$LD $LDFLAGS "$START_OBJ" "$SYSCALL_OBJ" "$STDIO_OBJ" "$STDLIB_OBJ" "$STRING_OBJ" "$FILE_OBJ" "$CTYPE_OBJ" "$MATH_OBJ" "$SYNC_OBJ" "$OBJ_FILE" "$LIBGCC_FILE" -o "$ELF_FILE"
if [ $? -ne 0 ]; then echo "Error: Linking failed"; exit 1; fi


# Step 4: Cleanup
echo "[4/4] Cleaning up intermediate files..."
rm "$OBJ_FILE"

echo "--- Success! Created $ELF_FILE ---"