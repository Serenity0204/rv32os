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

# Toolchain Variables
CC=riscv64-unknown-elf-gcc
LD=riscv64-unknown-elf-ld

# libgcc for 64-bit arithmetic + soft-float (guest math + Doom FixedMul/Div).
# Resolved via the driver so it tracks the installed toolchain multilib.
LIBGCC_FILE="$($CC -march=rv32im -mabi=ilp32 -print-libgcc-file-name)"

# GCC private headers (stdarg.h for printf-style code; freestanding-safe).
GCCINC="$($CC -print-file-name=include)"
INCLUDE_DIRS="$INCLUDE_DIRS -I$GCCINC"

# Flags
CFLAGS="-march=rv32im -mabi=ilp32 -c -nostdlib -nostdinc -fno-builtin -mno-relax"
LDFLAGS="-m elf32lriscv -T scripts/linker.ld -nostdlib"

echo "--- Building $SOURCE_FILE in directory: $DIR_NAME ---"
# Step 1: Compile Helpers (start.S, syscalls.c, stdio.c, stdlib.c, string/file/ctype/math)
if [ ! -f "$START_OBJ" ] || [ ! -f "$SYSCALL_OBJ" ] || [ ! -f "$STDIO_OBJ" ] || [ ! -f "$STDLIB_OBJ" ] || [ ! -f "$STRING_OBJ" ] || [ ! -f "$FILE_OBJ" ] || [ ! -f "$CTYPE_OBJ" ] || [ ! -f "$MATH_OBJ" ]; then
    echo "[1/4] Compiling System Libs..."
    $CC $CFLAGS $INCLUDE_DIRS "$START_SRC" -o "$START_OBJ"
    $CC $CFLAGS $INCLUDE_DIRS "$SYSCALL_SRC" -o "$SYSCALL_OBJ"
    $CC $CFLAGS $INCLUDE_DIRS "$STDIO_SRC" -o "$STDIO_OBJ"
    $CC $CFLAGS $INCLUDE_DIRS "$STDLIB_SRC" -o "$STDLIB_OBJ"
    $CC $CFLAGS $INCLUDE_DIRS "$STRING_SRC" -o "$STRING_OBJ"
    $CC $CFLAGS $INCLUDE_DIRS "$FILE_SRC" -o "$FILE_OBJ"
    $CC $CFLAGS $INCLUDE_DIRS "$CTYPE_SRC" -o "$CTYPE_OBJ"
    $CC $CFLAGS $INCLUDE_DIRS "$MATH_SRC" -o "$MATH_OBJ"
else
    echo "[1/4] System Libs already compiled."
fi


# Step 2: Compile to Object file
echo "[2/4] Compiling..."
$CC $CFLAGS $INCLUDE_DIRS "$SOURCE_FILE" -o "$OBJ_FILE"
if [ $? -ne 0 ]; then echo "Error: Compilation failed"; exit 1; fi

# Step 3: Link to ELF
echo "[3/5] Linking..."
$LD $LDFLAGS "$START_OBJ" "$SYSCALL_OBJ" "$STDIO_OBJ" "$STDLIB_OBJ" "$STRING_OBJ" "$FILE_OBJ" "$CTYPE_OBJ" "$MATH_OBJ" "$OBJ_FILE" "$LIBGCC_FILE" -o "$ELF_FILE"
if [ $? -ne 0 ]; then echo "Error: Linking failed"; exit 1; fi


# Step 4: Cleanup
echo "[4/4] Cleaning up intermediate files..."
rm "$OBJ_FILE"

echo "--- Success! Created $BIN_FILE ---"