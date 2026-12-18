#include "../src/fish_guide.h"
#include <cstdio>
#include <vector>

static bool writePpm(const char *path, const uint16_t *pixels) {
    FILE *file = fopen(path, "wb");
    if (!file) return false;
    fprintf(file, "P6\n%d %d\n255\n", aquarium::W, aquarium::H);
    for (int i = 0; i < aquarium::W * aquarium::H; ++i) {
        const uint16_t color = pixels[i];
        const unsigned char rgb[] = {static_cast<unsigned char>(((color >> 11) & 31) * 255 / 31),
                                     static_cast<unsigned char>(((color >> 5) & 63) * 255 / 63),
                                     static_cast<unsigned char>((color & 31) * 255 / 31)};
        fwrite(rgb, 1, 3, file);
    }
    return fclose(file) == 0;
}

int main() {
    aquarium::Scene scene;
    std::vector<uint16_t> pixels(aquarium::W * aquarium::H);
    for (int i = 0; i < 100; ++i) scene.step(.033f);
    scene.draw(pixels.data());
    aquarium::drawGuideButton(pixels.data());
    aquarium::drawQuietButton(pixels.data(), scene.isQuiet());
    if (!writePpm("preview/prototype.ppm", pixels.data())) return 1;
    for (unsigned i = 0; i < aquarium::SpeciesCount; ++i) {
        char path[40];
        snprintf(path, sizeof(path), "preview/guide-%u.ppm", i);
        aquarium::drawFishGuide(pixels.data(), i, .7f);
        if (!writePpm(path, pixels.data())) return 1;
    }
}
