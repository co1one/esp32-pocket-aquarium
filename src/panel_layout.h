#pragma once
#include "scene.h"

namespace aquarium {
// The controller stays in the vendor's portrait mode. The framebuffer
// and touch share inverse transforms for the same 90-degree rotation.
inline void packPortraitRows(const uint16_t *pixels, uint8_t *bytes,
                             int firstRow, int rowCount) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    uint16_t *out16 = reinterpret_cast<uint16_t *>(bytes);
    for (int panelX = 0; panelX < H; ++panelX) {
        const uint16_t *source = pixels + (H - 1 - panelX) * W + firstRow;
        uint16_t *dst = out16 + panelX;
        for (int row = 0; row < rowCount; ++row) {
            *dst = source[row];
            dst += H;
        }
    }
#else
    for (int panelX = 0; panelX < H; ++panelX) {
        const uint16_t *source = pixels + (H - 1 - panelX) * W + firstRow;
        for (int row = 0; row < rowCount; ++row) {
            const uint16_t pixel = source[row];
            const int offset = 2 * (row * H + panelX);
            bytes[offset] = static_cast<uint8_t>(pixel);
            bytes[offset + 1] = static_cast<uint8_t>(pixel >> 8);
        }
    }
#endif
}
}
