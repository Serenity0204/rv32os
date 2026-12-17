#!/bin/bash

# Usage: bash build.sh [Release|Debug] (default: Release; the simulator is
# ~25x faster optimized - required for anything interactive)
BUILD_TYPE="${1:-Release}"

# keep a fetched Doom WAD (scripts/fetch_doom.sh puts it in build/)
find build -mindepth 1 ! -name doom1.wad -delete 2> /dev/null
rm -f programs/*.bin
rm -f programs/*.o
rm -f user/lib/*.o
mkdir -p build
cd build
cmake .. -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
make -j$(nproc)
