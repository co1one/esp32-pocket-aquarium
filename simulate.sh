#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
# Arduino CLI may clean build/ during firmware compilation.
mkdir -p host-build
c++ -std=c++17 -O2 -Wall -Wextra src/scene.cpp simulator/main.cpp $(pkg-config --cflags --libs sdl2) -o host-build/aquarium-simulator
exec env -u LD_PRELOAD ./host-build/aquarium-simulator "$@"
