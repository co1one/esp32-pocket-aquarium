#pragma once
#include <cstdint>
#include <cstddef>
#include <algorithm>
#include <string>
#include <vector>
#include "../../src/storage_manager.h"
#include "../../src/gallery_index.h"
#include "../../src/audio_upload_session.h"

namespace aquarium_test {

// Section B17 & 9.1: Mutation counters for strict ReadOnly / RecoveryRequired / MountFailed 0-write verification.
struct MutationCounters {
    uint32_t writeCount = 0;
    uint32_t removeCount = 0;
    uint32_t renameCount = 0;
    uint32_t mkdirCount = 0;
    uint32_t truncateCount = 0;

    uint32_t total() const {
        return writeCount + removeCount + renameCount + mkdirCount + truncateCount;
    }
    void reset() {
        writeCount = 0;
        removeCount = 0;
        renameCount = 0;
        mkdirCount = 0;
        truncateCount = 0;
    }
};

// Reusable countdown trigger: returns true when countdown transitions from 1 -> 0.
inline bool hitCountdown(int &countdown) {
    if (countdown > 0) {
        --countdown;
        return countdown == 0;
    }
    return false;
}

// Deterministic, uniquely identifiable 320x240 RGB565 frame (153,600 bytes) for photo `id`.
inline void makeFrame(uint32_t id, std::vector<uint16_t> &buf) {
    buf.resize(aquarium::GalleryFrameBytes / sizeof(uint16_t));
    const uint16_t seed = static_cast<uint16_t>((id * 2654435761u) >> 16);
    const uint16_t fill = static_cast<uint16_t>(seed ^ 0x5A3Cu);
    std::fill(buf.begin(), buf.end(), fill);
    buf[0] = static_cast<uint16_t>(id & 0xFFFFu);
    buf[1] = static_cast<uint16_t>((id >> 16) & 0xFFFFu);
    buf[12345] = static_cast<uint16_t>(id ^ 0xBEEFu);
    buf[buf.size() - 1] = static_cast<uint16_t>((id * 37u) & 0xFFFFu);
}

inline uint32_t frameIdFromPixels(const std::vector<uint16_t> &buf) {
    return uint32_t(buf[0]) | (uint32_t(buf[1]) << 16);
}

// Builds a valid ADP1 IMA-ADPCM payload with a unique content pattern for byte-exact verification.
inline std::vector<uint8_t> makeValidAdp(uint32_t sampleCount, uint8_t tagByte, bool loop = true) {
    const size_t dataBytes = (size_t(sampleCount) + 1u) / 2u;
    std::vector<uint8_t> out(sizeof(aquarium::AdpHeader) + dataBytes);
    auto put32 = [](uint8_t *p, uint32_t v) {
        p[0] = uint8_t(v);
        p[1] = uint8_t(v >> 8);
        p[2] = uint8_t(v >> 16);
        p[3] = uint8_t(v >> 24);
    };
    auto put16 = [](uint8_t *p, uint16_t v) {
        p[0] = uint8_t(v);
        p[1] = uint8_t(v >> 8);
    };
    put32(out.data() + 0, aquarium::AdpMagic);
    put32(out.data() + 4, aquarium::AdpSampleRate);
    put32(out.data() + 8, sampleCount);
    put16(out.data() + 12, uint16_t((loop ? aquarium::AdpFlagLoop : 0u) | aquarium::AdpFlagCustom));
    put16(out.data() + 14, 0u);
    for (size_t i = 0; i < dataBytes; ++i) {
        out[sizeof(aquarium::AdpHeader) + i] = uint8_t((tagByte + i * 13u) & 0xFFu);
    }
    return out;
}

} // namespace aquarium_test
