#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build preview
c++ -std=c++17 -O2 src/scene.cpp tests/render.cpp -o build/render-preview
./build/render-preview
convert preview/prototype.ppm preview/prototype.png
convert preview/night-mode.ppm preview/night-mode.png
convert preview/puffer-interaction.ppm preview/puffer-interaction.png
convert preview/volume-popup.ppm preview/volume-popup.png
convert preview/wonder-whale.ppm preview/wonder-whale.png
convert preview/wonder-submarine.ppm preview/wonder-submarine.png
convert preview/wonder-mermaid.ppm preview/wonder-mermaid.png
convert preview/wonder-moon-jellies.ppm preview/wonder-moon-jellies.png
convert preview/wonder-rainbow.ppm preview/wonder-rainbow.png
convert preview/wonder-manta.ppm preview/wonder-manta.png
convert preview/wonder-rain.ppm preview/wonder-rain.png
convert preview/wonder-bottle.ppm preview/wonder-bottle.png
convert preview/settings-menu.ppm preview/settings-menu.png
convert preview/settings-tab2.ppm preview/settings-tab2.png
convert preview/sunset-clock.ppm preview/sunset-clock.png
convert preview/pomodoro-popup.ppm preview/pomodoro-popup.png
convert preview/theme-sakura.ppm preview/theme-sakura.png
convert preview/theme-aurora.ppm preview/theme-aurora.png
convert preview/new-creatures.ppm preview/new-creatures.png
convert preview/pure-view-mist.ppm preview/pure-view-mist.png
convert preview/puffer-megablast.ppm preview/puffer-megablast.png
convert preview/living-ocean-guest.ppm preview/living-ocean-guest.png
convert preview/species-theater.ppm preview/species-theater.png
convert preview/godrays-anemone-snow.ppm preview/godrays-anemone-snow.png
convert preview/sync-overlay.ppm preview/sync-overlay.png
convert preview/guide-0.ppm preview/guide-0.png
convert preview/guide-22.ppm preview/guide-22.png
convert preview/guide-16-clue.ppm preview/guide-16-clue.png
convert preview/guide-16-replay.ppm preview/guide-16-replay.png
convert preview/guide-23.ppm preview/guide-23.png
convert preview/guide-24.ppm preview/guide-24.png
convert preview/shutdown-anim.ppm preview/shutdown-anim.png
montage preview/guide-16.ppm preview/guide-17.ppm preview/guide-18.ppm \
  preview/guide-19.ppm preview/guide-20.ppm preview/guide-21.ppm \
  -tile 3x2 -geometry +3+3 -background "#d4e8e2" preview/guide-new-6.png
montage preview/guide-[0-9].ppm preview/guide-1[0-5].ppm \
  -tile 4x4 -geometry +3+3 -background "#d4e8e2" preview/fish-guide.png
printf '生成 %s\n' "$PWD/preview/prototype.png"
