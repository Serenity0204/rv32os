#!/bin/bash

# Usage: bash build.sh [Release|Debug] (default: Release; the simulator is
# ~25x faster optimized - required for anything interactive)
BUILD_TYPE="${1:-Release}"

rm -rf build
rm -f programs/*.bin
rm -f programs/*.o
rm -f user/lib/*.o
mkdir build
cd build
cmake .. -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
make -j$(nproc)
