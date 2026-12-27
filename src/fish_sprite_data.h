// v43.5 Unified 3D Species Dimensions Table (226.2 KiB legacy 2D pixel arrays removed;
// all 22 species render natively via fish_3d.hpp / fish_3d_special.hpp and 3D Guide thumbnails!)
#pragma once
#include <stdint.h>
namespace aquarium::fish_sprites {
struct Sprite { uint8_t width, height, displayHeight; };

constexpr Sprite sprites[] = {
    {66, 44, 25},   // 0 Goldfish
    {78, 44, 22},   // 1 Blue Tang
    {57, 44, 26},   // 2 Betta
    {70, 44, 22},   // 3 Clownfish
    {61, 44, 24},   // 4 Pearl Gourami
    {87, 44, 20},   // 5 Guppy
    {48, 44, 25},   // 6 Congo Puffer
    {119, 44, 14},  // 7 Neon Tetra
    {40, 44, 33},   // 8 Angelfish
    {44, 44, 29},   // 9 Discus
    {20, 44, 33},   // 10 Seahorse
    {43, 44, 30},   // 11 Lionfish
    {47, 44, 25},   // 12 Golden Puffer
    {45, 44, 25},   // 13 Coral Puffer
    {32, 44, 33},   // 14 Starlight Jellyfish
    {71, 44, 22},   // 15 Sakura Axolotl
    {44, 44, 26},   // 16 Coral Octopus
    {76, 44, 26},   // 17 Sea Turtle
    {53, 44, 23},   // 18 Yellow Boxfish
    {70, 44, 26},   // 19 Tancho Koi
    {66, 44, 25},   // 20 Beluga Whale
    {78, 44, 28},   // 21 Ice Leafy Seadragon
};
}
