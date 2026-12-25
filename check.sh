#!/bin/sh
set -eu
cd "$(dirname "$0")"
if ! command -v cmake >/dev/null && [ -x build/tools/usr/bin/cmake ]; then
    export PATH="$PWD/build/tools/usr/bin:$PATH"
    export LD_LIBRARY_PATH="$PWD/build/tools/usr/lib/$(g++ -print-multiarch)${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
