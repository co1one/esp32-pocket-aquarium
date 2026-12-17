#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
c++ -std=c++17 -Wall -Wextra -fsanitize=address,undefined src/scene.cpp tests/scene_test.cpp -o build/scene_test
env -u LD_PRELOAD ./build/scene_test
SDL_VIDEODRIVER=dummy ./simulate.sh --smoke-test
