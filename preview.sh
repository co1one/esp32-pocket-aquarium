#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build preview
c++ -std=c++17 -O2 src/scene.cpp tests/render.cpp -o build/render-preview
./build/render-preview
convert preview/prototype.ppm preview/prototype.png
printf '生成 %s\n' "$PWD/preview/prototype.png"
