#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build preview
c++ -std=c++17 -O2 src/scene.cpp tests/render.cpp -o build/render-preview
./build/render-preview
convert preview/prototype.ppm preview/prototype.png
montage preview/guide-[0-9].ppm preview/guide-10.ppm preview/guide-11.ppm \
  -tile 4x3 -geometry +3+3 -background "#122f3f" preview/fish-guide.png
printf '生成 %s\n' "$PWD/preview/prototype.png"
