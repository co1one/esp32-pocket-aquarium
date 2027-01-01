#pragma once
// Pocket Crayon Aquarium V43.9.3 — Durable Polaroid Save & Delete Transaction Records
// Pure C++17, zero heap allocation, host-testable & ESP32-S3 production shared.
// Solves B25 (missing newest index), B26 (power cut after frame write before index commit,
// including identical-pixel consecutive photos), and B27 (deleted photo resurrection on
// failed physical cleanup + latest index corruption/loss).

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "storage_manager.h"

namespace aquarium {

// Little-endian serialization helpers & CRC32 shared by gallery_index.h and gallery_transaction.h.
inline uint32_t galleryTxCrc32Update(uint32_t crc, const void *data, size_t len) {
    const auto *p = static_cast<const uint8_t *>(data);
    for (size_t i = 0; i < len; ++i) {
        crc ^= p[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return crc;
}

inline uint32_t galleryTxCrc32Bytes(const void *data, size_t len) {
    return galleryTxCrc32Update(0xFFFFFFFFu, data, len) ^ 0xFFFFFFFFu;
}

// ============================================================================
// 1. Photo Save Transaction Record: /polaroids/tx_save.bin (44 bytes fixed LE)
// ============================================================================
inline constexpr const char *GallerySaveTxPath = "/polaroids/tx_save.bin";
inline constexpr uint32_t GallerySaveTxMagic   = 0x31585450u; // "PTX1"
inline constexpr uint16_t GallerySaveTxVersion = 1u;
inline constexpr size_t   GallerySaveTxBytes   = 44u;

enum class PhotoTxPhase : uint8_t {
    None           = 0,
    Prepared       = 1, // Slot + identity (shotNum, expectedPixelCrc, targetGen) written BEFORE sX.raw
    PixelVerified  = 2, // Optional intermediate phase
    IndexCommitted = 3  // Committed; pending cleanup
};

struct GallerySaveTxRecord {
    uint32_t magic            = GallerySaveTxMagic;
    uint16_t version          = GallerySaveTxVersion;
    uint8_t  phase            = static_cast<uint8_t>(PhotoTxPhase::Prepared);
    uint8_t  physicalSlot     = 0xFFu;
    uint32_t baseGeneration   = 0u;
    uint32_t targetGeneration = 0u;
    uint32_t shotNumber       = 0u;
    uint32_t expectedPixelCrc = 0u;
    uint32_t expectedBytes    = 320u * 240u * 2u;
    uint16_t year             = 0u;
    uint8_t  month            = 0u;
    uint8_t  day              = 0u;
    uint8_t  evictedSlot      = 0xFFu;
    uint8_t  flags            = 0u; // bit0 = hasExpectedCrc
    uint16_t reserved         = 0u;
    uint32_t evictedPixelCrc  = 0u;
    // + 4-byte CRC32 at offset 40 -> total 44 bytes!
};

inline void serializeGallerySaveTx(const GallerySaveTxRecord &r, uint8_t out[GallerySaveTxBytes]) {
    std::memset(out, 0, GallerySaveTxBytes);
    auto put16 = [](uint8_t *p, uint16_t v) {
        p[0] = uint8_t(v & 0xFFu);
        p[1] = uint8_t((v >> 8) & 0xFFu);
    };
    auto put32 = [](uint8_t *p, uint32_t v) {
        p[0] = uint8_t(v & 0xFFu);
        p[1] = uint8_t((v >> 8) & 0xFFu);
        p[2] = uint8_t((v >> 16) & 0xFFu);
        p[3] = uint8_t((v >> 24) & 0xFFu);
    };
    put32(out + 0,  r.magic);
    put16(out + 4,  r.version);
    out[6] = r.phase;
    out[7] = r.physicalSlot;
    put32(out + 8,  r.baseGeneration);
    put32(out + 12, r.targetGeneration);
    put32(out + 16, r.shotNumber);
    put32(out + 20, r.expectedPixelCrc);
    put32(out + 24, r.expectedBytes);
    put16(out + 28, r.year);
    out[30] = r.month;
    out[31] = r.day;
    out[32] = r.evictedSlot;
    out[33] = r.flags;
    put16(out + 34, r.reserved);
    put32(out + 36, r.evictedPixelCrc);
    put32(out + 40, galleryTxCrc32Bytes(out, 40u));
}

inline FileCheckResult deserializeGallerySaveTxChecked(const uint8_t in[GallerySaveTxBytes],
                                                       GallerySaveTxRecord &out,
                                                       uint8_t maxPhysSlots = 13u) {
    auto get16 = [](const uint8_t *p) -> uint16_t {
        return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
    };
    auto get32 = [](const uint8_t *p) -> uint32_t {
        return uint32_t(p[0]) | (uint32_t(p[1]) << 8) |
               (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
    };
    const uint32_t storedCrc = get32(in + 40u);
    if (storedCrc != galleryTxCrc32Bytes(in, 40u)) return FileCheckResult::ChecksumMismatch;

    GallerySaveTxRecord r{};
    r.magic = get32(in + 0);
    r.version = get16(in + 4);
    if (r.magic != GallerySaveTxMagic) return FileCheckResult::InvalidFormat;
    if (r.version > GallerySaveTxVersion) return FileCheckResult::UnsupportedVersion;
    if (r.version == 0u) return FileCheckResult::InvalidFormat;
    r.phase = in[6];
    r.physicalSlot = in[7];
    if (r.phase < static_cast<uint8_t>(PhotoTxPhase::Prepared) ||
        r.phase > static_cast<uint8_t>(PhotoTxPhase::IndexCommitted)) {
        return FileCheckResult::InvalidFormat;
    }
    if (r.physicalSlot >= maxPhysSlots) return FileCheckResult::InvalidFormat;
    r.baseGeneration = get32(in + 8);
    r.targetGeneration = get32(in + 12);
    r.shotNumber = get32(in + 16);
    r.expectedPixelCrc = get32(in + 20);
    r.expectedBytes = get32(in + 24);
    r.year = get16(in + 28);
    r.month = in[30];
    r.day = in[31];
    r.evictedSlot = in[32];
    r.flags = in[33];
    r.reserved = get16(in + 34);
    r.evictedPixelCrc = get32(in + 36);
    if (r.expectedBytes != 320u * 240u * 2u) return FileCheckResult::InvalidFormat;
    out = r;
    return FileCheckResult::Valid;
}

// ============================================================================
// 2. Identity-Bound Photo Deletion Record: /polaroids/del_s{p}.bin (36 bytes LE)
// ============================================================================
inline constexpr uint32_t GalleryDeleteMagic   = 0x314C4450u; // "PDL1"
inline constexpr uint16_t GalleryDeleteVersion = 1u;
inline constexpr size_t   GalleryDeleteBytes   = 36u;

enum class GalleryDeleteState : uint8_t {
    None      = 0,
    Committed = 1 // Photo identity confirmed deleted; MUST NOT resurrect on fallback or orphan scan!
};

struct GalleryDeleteRecord {
    uint32_t magic            = GalleryDeleteMagic;
    uint16_t version          = GalleryDeleteVersion;
    uint8_t  state            = static_cast<uint8_t>(GalleryDeleteState::Committed);
    uint8_t  physicalSlot     = 0xFFu;
    uint32_t shotNumber       = 0u; // Exact shotNum of deleted photo (0 if recovered orphan)
    uint32_t slotGeneration   = 0u; // Pre-delete meta.generation
    uint32_t targetGalleryGen = 0u; // Post-delete meta.generation (= slotGeneration + 1)
    uint32_t pixelCrc         = 0u; // Exact CRC32 of deleted photo pixels
    uint32_t flags            = 0u; // bit0 = hasPixelCrc
    uint32_t reserved         = 0u;
    // + 4-byte CRC32 at offset 32 -> total 36 bytes!
};

inline constexpr uint32_t GalleryDeleteFlagHasCrc = 1u << 0;

inline void formatGalleryDeletePath(uint8_t physSlot, char out[32]) {
    std::snprintf(out, 32, "/polaroids/del_s%u.bin", unsigned(physSlot));
}

inline void serializeGalleryDeleteRecord(const GalleryDeleteRecord &r, uint8_t out[GalleryDeleteBytes]) {
    std::memset(out, 0, GalleryDeleteBytes);
    auto put16 = [](uint8_t *p, uint16_t v) {
        p[0] = uint8_t(v & 0xFFu);
        p[1] = uint8_t((v >> 8) & 0xFFu);
    };
    auto put32 = [](uint8_t *p, uint32_t v) {
        p[0] = uint8_t(v & 0xFFu);
        p[1] = uint8_t((v >> 8) & 0xFFu);
        p[2] = uint8_t((v >> 16) & 0xFFu);
        p[3] = uint8_t((v >> 24) & 0xFFu);
    };
    put32(out + 0,  r.magic);
    put16(out + 4,  r.version);
    out[6] = r.state;
    out[7] = r.physicalSlot;
    put32(out + 8,  r.shotNumber);
    put32(out + 12, r.slotGeneration);
    put32(out + 16, r.targetGalleryGen);
    put32(out + 20, r.pixelCrc);
    put32(out + 24, r.flags);
    put32(out + 28, r.reserved);
    put32(out + 32, galleryTxCrc32Bytes(out, 32u));
}

inline FileCheckResult deserializeGalleryDeleteRecordChecked(const uint8_t in[GalleryDeleteBytes],
                                                             GalleryDeleteRecord &out,
                                                             uint8_t expectedPhysSlot,
                                                             uint8_t maxPhysSlots = 13u) {
    auto get16 = [](const uint8_t *p) -> uint16_t {
        return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
    };
    auto get32 = [](const uint8_t *p) -> uint32_t {
        return uint32_t(p[0]) | (uint32_t(p[1]) << 8) |
               (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
    };
    const uint32_t storedCrc = get32(in + 32u);
    if (storedCrc != galleryTxCrc32Bytes(in, 32u)) return FileCheckResult::ChecksumMismatch;

    GalleryDeleteRecord r{};
    r.magic = get32(in + 0);
    r.version = get16(in + 4);
    if (r.magic != GalleryDeleteMagic) return FileCheckResult::InvalidFormat;
    if (r.version > GalleryDeleteVersion) return FileCheckResult::UnsupportedVersion;
    if (r.version == 0u) return FileCheckResult::InvalidFormat;
    r.state = in[6];
    r.physicalSlot = in[7];
    if (r.state != static_cast<uint8_t>(GalleryDeleteState::Committed)) return FileCheckResult::InvalidFormat;
    if (r.physicalSlot >= maxPhysSlots || r.physicalSlot != expectedPhysSlot) return FileCheckResult::InvalidFormat;
    r.shotNumber = get32(in + 8);
    r.slotGeneration = get32(in + 12);
    r.targetGalleryGen = get32(in + 16);
    r.pixelCrc = get32(in + 20);
    r.flags = get32(in + 24);
    r.reserved = get32(in + 28);
    out = r;
    return FileCheckResult::Valid;
}

} // namespace aquarium
