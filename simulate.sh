#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
c++ -std=c++17 -O2 -Wall -Wextra src/scene.cpp simulator/main.cpp $(pkg-config --cflags --libs sdl2) -o build/aquarium-simulator
exec env -u LD_PRELOAD ./build/aquarium-simulator "$@"
