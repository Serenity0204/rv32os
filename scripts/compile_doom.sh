#!/bin/bash

# Builds programs/doom.elf from the fetched doomgeneric sources (bash scripts/fetch_doom.sh) and user/doom.
# Own copy of the libc objects (-O2): does not share user/lib/*.o with compile.sh.
set -euo pipefail

cd "$(dirname "$0")/.."

DG_DIR=third_party/doomgeneric/doomgeneric
OBJ_DIR=build/doom_obj
ELF_FILE=programs/doom.elf

RISCV_PREFIX="${RISCV_PREFIX:-riscv64-unknown-elf-}"
CC="${RISCV_PREFIX}gcc"
LD="${RISCV_PREFIX}ld"
# there is no rv32ima ilp32 multilib for libgcc, rv32im is the same code
LIBGCC_FILE="$($CC -march=rv32im -mabi=ilp32 -print-libgcc-file-name)"
GCCINC="$($CC -print-file-name=include)"

CFLAGS="-march=rv32ima -mabi=ilp32 -c -O2 -nostdlib -nostdinc -fno-builtin -mno-relax -fcommon -Wimplicit-function-declaration -Wint-conversion -Wincompatible-pointer-types"
CFLAGS="$CFLAGS -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200 -DNORMALUNIX -DSYSCALL_NO_KEYS -DCMAP256"
INCLUDE_DIRS="-Iuser/lib -I$DG_DIR -I$GCCINC"

# platform backends and sound are left out (FEATURE_SOUND is not defined)
SKIP=" doomgeneric_allegro doomgeneric_emscripten doomgeneric_linuxvt doomgeneric_sdl doomgeneric_soso doomgeneric_sosox doomgeneric_win doomgeneric_xlib i_allegromusic i_allegrosound i_sdlmusic i_sdlsound "

mkdir -p "$OBJ_DIR/lib" "$OBJ_DIR/doom" programs

SOURCES=()
for src in user/lib/start.S user/lib/*.c; do SOURCES+=("$src|$OBJ_DIR/lib/$(basename "${src%.*}").o"); done
for src in "$DG_DIR"/*.c; do
    name=$(basename "${src%.c}")
    [[ "$SKIP" == *" $name "* ]] && continue
    SOURCES+=("$src|$OBJ_DIR/doom/$name.o")
done
SOURCES+=("user/doom/doomgeneric_rv32os.c|$OBJ_DIR/doom/doomgeneric_rv32os.o")

compile_one()
{
    local src="${1%%|*}" obj="${1##*|}"
    if [ -f "$obj" ] && [ ! "$src" -nt "$obj" ] && [ ! scripts/compile_doom.sh -nt "$obj" ] && [ -z "$(find user/lib -name '*.h' -newer "$obj")" ]; then return; fi
    $CC $CFLAGS $INCLUDE_DIRS "$src" -o "$obj.$$.tmp" && mv -f "$obj.$$.tmp" "$obj"
}
export -f compile_one
export CC CFLAGS INCLUDE_DIRS

printf '%s\n' "${SOURCES[@]}" | xargs -P "$(nproc)" -I{} bash -c 'compile_one "{}"'

OBJS=()
for entry in "${SOURCES[@]}"; do OBJS+=("${entry##*|}"); done
# start.o is first in OBJS: _start is the entry point
$LD -m elf32lriscv -T scripts/linker.ld -nostdlib "${OBJS[@]}" "$LIBGCC_FILE" -o "$ELF_FILE"
echo "--- Success! Created $ELF_FILE ---"
