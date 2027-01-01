#pragma once
// Pocket Crayon Aquarium V43.9.3 (B29) — Host-Testable Orphan/Candidate Photo Recovery Controller
// Pure C++17, zero heap allocation, strict identity token verification, never serves deleted photos
// or arbitrary paths, never fabricates unknown metadata, handles full-album (12/12) safely.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "gallery_index.h"

namespace aquarium {

struct RecoveryCandidate {
    uint8_t physSlot = GallerySlotNone;
    PhysicalSlotState state = PhysicalSlotState::Unknown;
    size_t fileBytes = 0u;
    uint32_t currentCrc = 0u;
    bool hasTrustedOriginalCrc = false; // true ONLY when backed by matching durable tx_save.bin!
    uint16_t year = 0u;                 // 0 = 未知 (NEVER fabricated!)
    uint8_t month = 0u;
    uint8_t day = 0u;
    uint32_t shotNum = 0u;              // 0 = 未知 (NEVER fabricated!)
    bool readable = false;
    bool restorable = false;
    char token[24]{};
};

struct RecoveryInventory {
    RecoveryCandidate items[GalleryPhysicalSlots]{};
    uint8_t count = 0u;
    uint8_t restorableCount = 0u;
    uint8_t albumCount = 0u;
    uint8_t albumCap = GalleryLogicalCap;
    bool albumFull = false;
    bool canFreeSlot = false;
    bool hasUncertainty = false;
    bool isReadOnly = false;
    GalleryState galleryState = GalleryState::Uninitialized;
    uint8_t corruptPhotoCount = 0u;
    uint8_t uncertainPhotoCount = 0u;
    uint32_t totalReadFailures = 0u;
    uint32_t transientReadFailures = 0u;
};

inline void formatRecoveryToken(uint8_t physSlot, uint32_t crc, char out[24]) {
    std::snprintf(out, 24, "s%u_%08lx", unsigned(physSlot), static_cast<unsigned long>(crc));
}

// Strictly validates client-supplied token ("s<slot>_<8-hex-crc>") against expected physical slot.
// Rejects arbitrary paths, extra suffixes, out-of-range slots, or malformed hex.
inline bool parseRecoveryToken(const char *tok, uint8_t expectedPhysSlot, uint32_t &outCrc) {
    outCrc = 0u;
    if (!tok || expectedPhysSlot >= GalleryPhysicalSlots) return false;
    if (tok[0] != 's') return false;
    const char *p = tok + 1;
    if (*p < '0' || *p > '9') return false;
    unsigned slotVal = 0u;
    while (*p >= '0' && *p <= '9') {
        slotVal = slotVal * 10u + unsigned(*p - '0');
        if (slotVal >= GalleryPhysicalSlots) return false;
        ++p;
    }
    if (slotVal != unsigned(expectedPhysSlot) || *p != '_') return false;
    ++p;
    uint32_t crc = 0u;
    int hexDigits = 0;
    while (*p != '\0') {
        uint32_t v = 0u;
        if (*p >= '0' && *p <= '9') v = uint32_t(*p - '0');
        else if (*p >= 'a' && *p <= 'f') v = uint32_t(*p - 'a' + 10);
        else if (*p >= 'A' && *p <= 'F') v = uint32_t(*p - 'A' + 10);
        else return false;
        if (hexDigits >= 8) return false;
        crc = (crc << 4) | v;
        ++hexDigits;
        ++p;
    }
    if (hexDigits != 8) return false;
    outCrc = crc;
    return true;
}

// Strictly read-only scan of all unindexed recoverable / damaged candidate photos (0 disk writes!).
// Confirmed-deleted photos are NEVER exposed in RecoveryInventory!
inline void scanRecoveryCandidates(const GalleryIndexManager &gm, IGalleryFS &fs,
                                   RecoveryInventory &out, void (*yieldCb)() = nullptr) {
    out = RecoveryInventory{};
    out.albumCount = gm.count();
    out.albumCap = GalleryLogicalCap;
    out.albumFull = (gm.count() >= GalleryLogicalCap);
    out.canFreeSlot = gm.canFreeSlotForRecovery();
    out.hasUncertainty = gm.hasUncertainty() || gm.hasPendingIndeterminate();
    out.isReadOnly = fs.isReadOnly();
    out.galleryState = gm.galleryState();
    out.corruptPhotoCount = gm.corruptPhotoCount();
    out.uncertainPhotoCount = gm.uncertainPhotoCount();
    out.totalReadFailures = gm.totalReadFailureCount();
    out.transientReadFailures = gm.transientReadFailureCount();

    if (gm.galleryState() == GalleryState::Uninitialized) return;

    for (uint8_t p = 0u; p < GalleryPhysicalSlots; ++p) {
        const PhysicalSlotState ps = gm.classifyPhysicalSlot(fs, p);
        if (ps != PhysicalSlotState::RecoverableOrphan && ps != PhysicalSlotState::Corrupt) {
            continue;
        }
        char path[32];
        formatGallerySlotPath(p, path);
        size_t sz = 0u;
        const FileCheckResult st = fs.statFile(path, sz);
        if (st != FileCheckResult::Valid) continue;

        RecoveryCandidate cand{};
        cand.physSlot = p;
        cand.state = ps;
        cand.fileBytes = sz;

        if (ps == PhysicalSlotState::RecoverableOrphan && sz == GalleryFrameBytes) {
            uint32_t crc = 0u;
            const FileCheckResult crcR = fs.computeFileCrc32Stream(path, GalleryFrameBytes, crc, yieldCb);
            if (crcR != FileCheckResult::Valid) {
                cand.readable = false;
                cand.restorable = false;
            } else {
                // Double-check against committed deletion tombstones (B27 safety belt!)
                if (gm.hasCommittedDelete(p) &&
                    (gm.committedDelete(p).flags & GalleryDeleteFlagHasCrc) != 0u &&
                    gm.committedDelete(p).pixelCrc == crc) {
                    continue;
                }
                cand.currentCrc = crc;
                cand.readable = true;
                formatRecoveryToken(p, crc, cand.token);

                if (gm.hasPendingSaveCandidate()) {
                    const GallerySaveTxRecord &tx = gm.pendingSaveCandidate();
                    if (tx.physicalSlot == p && tx.expectedPixelCrc == crc) {
                        cand.hasTrustedOriginalCrc = true;
                        cand.year = tx.year;
                        cand.month = tx.month;
                        cand.day = tx.day;
                        cand.shotNum = tx.shotNumber;
                    }
                }
                cand.restorable = !out.isReadOnly && !out.hasUncertainty && !out.albumFull;
                if (cand.readable) ++out.restorableCount;
            }
        } else {
            // Incomplete / damaged file (Section 9.5 Case E): visible for diagnosis, NEVER restorable!
            cand.readable = false;
            cand.restorable = false;
            formatRecoveryToken(p, 0u, cand.token);
        }

        if (out.count < GalleryPhysicalSlots) {
            out.items[out.count++] = cand;
        }
    }
}

// Validates that (physSlot, tokenStr) currently refers to an intact, non-deleted RecoverableOrphan
// before serving /gallery_recovery_preview or /gallery_recovery_export!
inline bool validateRecoveryPreviewOrExport(const GalleryIndexManager &gm, IGalleryFS &fs,
                                            uint8_t physSlot, const char *tokenStr,
                                            uint32_t &outCrc, void (*yieldCb)() = nullptr) {
    outCrc = 0u;
    if (physSlot >= GalleryPhysicalSlots || gm.galleryState() == GalleryState::Uninitialized) return false;
    uint32_t wantCrc = 0u;
    if (!parseRecoveryToken(tokenStr, physSlot, wantCrc)) return false;
    if (gm.classifyPhysicalSlot(fs, physSlot) != PhysicalSlotState::RecoverableOrphan) return false;

    char path[32];
    formatGallerySlotPath(physSlot, path);
    size_t sz = 0u;
    if (fs.statFile(path, sz) != FileCheckResult::Valid || sz != GalleryFrameBytes) return false;

    uint32_t actualCrc = 0u;
    if (fs.computeFileCrc32Stream(path, GalleryFrameBytes, actualCrc, yieldCb) != FileCheckResult::Valid) return false;
    if (actualCrc != wantCrc) return false;

    // Never expose confirmed-deleted photos via preview/export!
    if (gm.hasCommittedDelete(physSlot) &&
        (gm.committedDelete(physSlot).flags & GalleryDeleteFlagHasCrc) != 0u &&
        gm.committedDelete(physSlot).pixelCrc == actualCrc) {
        return false;
    }
    outCrc = actualCrc;
    return true;
}

// Formats compact zero-heap JSON for GET /gallery_recovery.
inline size_t formatRecoveryInventoryJson(const GalleryIndexManager &gm, const RecoveryInventory &inv,
                                          char *out, size_t outCap) {
    if (!out || outCap < 64u) return 0u;
    size_t pos = 0u;
    auto append = [&](const char *s) {
        if (!s || pos + 1u >= outCap) return;
        const size_t n = std::strlen(s);
        const size_t cp = (pos + n < outCap) ? n : (outCap - 1u - pos);
        std::memcpy(out + pos, s, cp);
        pos += cp;
        out[pos] = '\0';
    };

    char hdr[320];
    std::snprintf(
        hdr, sizeof(hdr),
        "{\"state\":\"%s\",\"state_zh\":\"%s\",\"album_count\":%u,\"album_cap\":%u,"
        "\"album_full\":%s,\"can_free_slot\":%s,\"has_uncertainty\":%s,\"readonly\":%s,"
        "\"corrupt_count\":%u,\"uncertain_count\":%u,\"read_fails\":%lu,\"transient_fails\":%lu,"
        "\"orphan_count\":%u,\"items\":[",
        galleryStateAscii(inv.galleryState), galleryStateZh(inv.galleryState),
        unsigned(inv.albumCount), unsigned(inv.albumCap),
        inv.albumFull ? "true" : "false", inv.canFreeSlot ? "true" : "false",
        inv.hasUncertainty ? "true" : "false", inv.isReadOnly ? "true" : "false",
        unsigned(inv.corruptPhotoCount), unsigned(inv.uncertainPhotoCount),
        static_cast<unsigned long>(inv.totalReadFailures),
        static_cast<unsigned long>(inv.transientReadFailures),
        unsigned(inv.restorableCount));
    append(hdr);

    for (uint8_t i = 0u; i < inv.count; ++i) {
        const RecoveryCandidate &c = inv.items[i];
        if (i > 0u) append(",");
        char dateStr[20];
        if (c.year > 0u && c.month > 0u && c.day > 0u) {
            std::snprintf(dateStr, sizeof(dateStr), "%04u-%02u-%02u",
                          unsigned(c.year), unsigned(c.month), unsigned(c.day));
        } else {
            std::snprintf(dateStr, sizeof(dateStr), "未知");
        }
        char shotStr[20];
        if (c.shotNum > 0u) {
            std::snprintf(shotStr, sizeof(shotStr), "#%lu", static_cast<unsigned long>(c.shotNum));
        } else {
            std::snprintf(shotStr, sizeof(shotStr), "未知");
        }
        const char *statusZh = "照片数据不完整，暂时无法恢复到正式相册";
        if (c.readable) {
            statusZh = c.hasTrustedOriginalCrc
                     ? "文件完整可读取（事务校验已确认）"
                     : "文件可读取，原始完整性未确认";
        }
        char itemBuf[320];
        std::snprintf(
            itemBuf, sizeof(itemBuf),
            "{\"slot\":%u,\"state\":\"%s\",\"bytes\":%lu,\"size_kib\":%lu,"
            "\"date\":\"%s\",\"shot\":\"%s\",\"trusted_crc\":%s,"
            "\"readable\":%s,\"restorable\":%s,\"status_zh\":\"%s\",\"token\":\"%s\"}",
            unsigned(c.physSlot), physicalSlotStateAscii(c.state),
            static_cast<unsigned long>(c.fileBytes),
            static_cast<unsigned long>((c.fileBytes + 512u) / 1024u),
            dateStr, shotStr, c.hasTrustedOriginalCrc ? "true" : "false",
            c.readable ? "true" : "false", c.restorable ? "true" : "false",
            statusZh, c.token);
        append(itemBuf);
    }

    append("],\"formal\":[");
    if (inv.albumFull && inv.canFreeSlot) {
        for (uint8_t k = 0u; k < gm.count(); ++k) {
            if (k > 0u) append(",");
            const PolaroidMeta pm = gm.logicalPolaroidMeta(k);
            char dBuf[20];
            if (pm.year > 0u && pm.month > 0u && pm.day > 0u) {
                std::snprintf(dBuf, sizeof(dBuf), "%04u-%02u-%02u",
                              unsigned(pm.year), unsigned(pm.month), unsigned(pm.day));
            } else {
                std::snprintf(dBuf, sizeof(dBuf), "未知");
            }
            char sBuf[20];
            if (pm.shotNum > 0u) std::snprintf(sBuf, sizeof(sBuf), "#%u", unsigned(pm.shotNum));
            else std::snprintf(sBuf, sizeof(sBuf), "未知");
            char fBuf[96];
            std::snprintf(fBuf, sizeof(fBuf), "{\"idx\":%u,\"shot\":\"%s\",\"date\":\"%s\"}",
                          unsigned(k), sBuf, dBuf);
            append(fBuf);
        }
    }
    append("]}");
    return pos;
}

} // namespace aquarium
