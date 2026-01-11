#!/bin/bash
set -e
echo "Building..."
mkdir -p build
cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(sysctl -n hw.ncpu)
echo "Done! Binaries in build/"
