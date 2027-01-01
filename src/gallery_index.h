#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include "polaroid_store.h"
#include "storage_manager.h"
#include "ffat_file_probe.h"
#include "gallery_transaction.h"
#ifdef ARDUINO
#include <FFat.h>
#include <esp_heap_caps.h>
#include <cerrno>
#endif

namespace aquarium {

// v43.9.1 Fixed-Physical-Slot + A/B CRC32 Dual-Index Polaroid Gallery Engine
// (B03, B12, B13, B14, B15, B16, B17):
// - 12 logical photos backed by 13 fixed physical files (/polaroids/s0.raw .. s12.raw).
// - Deleting a photo updates ONLY the compact 240-byte A/B index (zero rewriting of remaining photos!).
// - Explicit GalleryState state machine strictly enforces read-only / degraded / corrupt write blocks internally!
// - Non-destructive startup loadAndRecover(): NEVER deletes orphan photos on transient read errors or fallback!
// - Explicit CommitResult (Success / Failed / Indeterminate) with bounded readback re-verification!
// - Streaming pixel CRC32 verification on savePhoto() (chunked readback, zero full-frame RAM copy, WDT-safe)!
// - Non-destructive legacy migration from 6-slot (POL7) & 12-slot ring (POL:) meta.bin with zero resurrection
//   once A/B metadata files exist on disk!

constexpr uint8_t GalleryLogicalCap    = 12u;
constexpr uint8_t GalleryPhysicalSlots = 13u;
static_assert(GalleryPhysicalSlots <= 16, "Physical slot mask capacity exceeded");
constexpr uint8_t GallerySlotNone      = 0xFFu;
constexpr size_t  GalleryFrameBytes    = 320u * 240u * sizeof(uint16_t); // 153,600 B
constexpr uint32_t GalleryMetaMagic    = 0x504F4C39u; // "POL9"
constexpr uint16_t GalleryMetaVersion  = 1u;
constexpr size_t  GalleryMetaBytes     = 28u + size_t(GalleryPhysicalSlots) * 16u + 4u; // 240 B exact!

constexpr uint8_t GallerySlotFlagHasCrc    = 1u << 0;
constexpr uint8_t GallerySlotFlagRetired   = 1u << 1; // B21: Slot was explicitly evicted or deleted by a committed index!
constexpr uint8_t GallerySlotFlagRecovered = 1u << 2; // B21: Adopted orphan photo (original date/shotNum unknown = 0)

// B21: Explicit physical slot classification — an unindexed file is NEVER treated as free unless confirmed Empty or ConfirmedRetired!
enum class PhysicalSlotState : uint8_t {
    Empty = 0,          // Confirmed NotFound on disk and unreferenced -> SAFE to write
    Active,             // Referenced by active formal index -> FORBIDDEN
    BackupReferenced,   // Referenced by backup index with active recovery value -> FORBIDDEN
    PendingTransaction, // Unconfirmed / Indeterminate transaction -> FORBIDDEN
    RecoverableOrphan,  // Full-size (153,600 B) photo on disk NOT in active index and NOT confirmed retired -> FORBIDDEN!
    ConfirmedRetired,   // Confirmed evicted or deleted by a healthy committed index -> SAFE to recycle
    Corrupt,            // Unexpected-size/partial file on disk not confirmed retired -> FORBIDDEN to auto-overwrite
    Unknown             // probeExists/statFile returned transient/uncertain error -> FORBIDDEN!
};

inline const char *physicalSlotStateAscii(PhysicalSlotState s) {
    switch (s) {
        case PhysicalSlotState::Empty:              return "EMPTY";
        case PhysicalSlotState::Active:             return "ACTIVE";
        case PhysicalSlotState::BackupReferenced:   return "BACKUP_REF";
        case PhysicalSlotState::PendingTransaction: return "PENDING_TX";
        case PhysicalSlotState::RecoverableOrphan:  return "RECOVERABLE_ORPHAN";
        case PhysicalSlotState::ConfirmedRetired:   return "CONFIRMED_RETIRED";
        case PhysicalSlotState::Corrupt:            return "CORRUPT";
        default:                                    return "UNKNOWN";
    }
}

enum class GalleryFailReason : uint8_t {
    None = 0,
    NotAllowed,
    LowSpace,
    NoSafeSlot,
    WriteFailed,
    CrcMismatch,
    CommitFailed,
    Indeterminate,
    ReadOnly,
    AlbumFull,
    AlreadyRestored,
    TokenMismatch,
    DeletedPhoto
};

inline const char *galleryFailReasonAscii(GalleryFailReason r) {
    switch (r) {
        case GalleryFailReason::None:            return "NONE";
        case GalleryFailReason::NotAllowed:      return "NOT_ALLOWED";
        case GalleryFailReason::LowSpace:        return "LOW_SPACE";
        case GalleryFailReason::NoSafeSlot:      return "NO_SAFE_SLOT";
        case GalleryFailReason::WriteFailed:     return "WRITE_FAIL";
        case GalleryFailReason::CrcMismatch:     return "CRC_MISMATCH";
        case GalleryFailReason::CommitFailed:    return "COMMIT_FAIL";
        case GalleryFailReason::Indeterminate:   return "INDETERMINATE";
        case GalleryFailReason::ReadOnly:        return "READONLY";
        case GalleryFailReason::AlbumFull:       return "ALBUM_FULL";
        case GalleryFailReason::AlreadyRestored: return "ALREADY_RESTORED";
        case GalleryFailReason::TokenMismatch:   return "TOKEN_MISMATCH";
        case GalleryFailReason::DeletedPhoto:    return "DELETED_PHOTO";
        default:                                 return "UNKNOWN";
    }
}

inline const char *galleryFailReasonZh(GalleryFailReason r) {
    switch (r) {
        case GalleryFailReason::None:            return "无";
        case GalleryFailReason::NotAllowed:      return "相册当前暂停修改";
        case GalleryFailReason::LowSpace:        return "存储空间不足";
        case GalleryFailReason::NoSafeSlot:      return "相册需要恢复，已暂停拍照避免覆盖历史照片";
        case GalleryFailReason::WriteFailed:     return "照片写入失败";
        case GalleryFailReason::CrcMismatch:     return "照片读回校验失败";
        case GalleryFailReason::CommitFailed:    return "索引提交失败";
        case GalleryFailReason::Indeterminate:   return "操作结果待确认，请稍后重新读取相册";
        case GalleryFailReason::ReadOnly:        return "存储处于只读保护";
        case GalleryFailReason::AlbumFull:       return "正式相册已满（12张），请先导出或腾出1个空位后再恢复";
        case GalleryFailReason::AlreadyRestored: return "该照片已在正式相册中";
        case GalleryFailReason::TokenMismatch:   return "照片状态已变化，请刷新恢复列表后重试";
        case GalleryFailReason::DeletedPhoto:    return "该照片已确认删除，禁止重新恢复";
        default:                                 return "未知错误";
    }
}

inline uint8_t galleryPopcount16(uint16_t mask) {
    uint8_t cnt = 0u;
    while (mask != 0u) {
        cnt = uint8_t(cnt + (mask & 1u));
        mask >>= 1u;
    }
    return cnt;
}

// Standard IEEE 802.3 CRC32 (compact 16-entry nibble LUT = 64 bytes ROM, zero heap).
inline uint32_t galleryCrc32Update(uint32_t crc, const uint8_t *data, size_t len) {
    static constexpr uint32_t kLut[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu,
        0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
        0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
        0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu
    };
    crc = ~crc;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        crc = (crc >> 4) ^ kLut[crc & 0x0Fu];
        crc = (crc >> 4) ^ kLut[crc & 0x0Fu];
    }
    return ~crc;
}

inline uint32_t galleryCrc32Bytes(const void *data, size_t len) {
    return galleryCrc32Update(0u, reinterpret_cast<const uint8_t *>(data), len);
}

struct GallerySlotMeta {
    uint16_t year = 0;
    uint8_t month = 0;
    uint8_t day = 0;
    uint8_t valid = 0;
    uint8_t flags = 0;
    uint32_t shotNum = 0;
    uint32_t pixelCrc = 0;
};

struct GalleryMeta {
    uint32_t magic = GalleryMetaMagic;
    uint16_t version = GalleryMetaVersion;
    uint8_t count = 0;
    uint32_t generation = 0;
    uint32_t totalShots = 0;
    uint8_t order[GalleryLogicalCap]{}; // newest-first physical slot IDs [0..12], unused = 0xFF
    GallerySlotMeta slots[GalleryPhysicalSlots]{};

    GalleryMeta() {
        for (uint8_t i = 0; i < GalleryLogicalCap; ++i) order[i] = GallerySlotNone;
    }
};

// B13 & B24: Explicit operational state machine governing browse / save / delete / cleanup permissions.
enum class GalleryState : uint8_t {
    Uninitialized = 0,
    Empty,
    Ready,
    DeleteOnly, // B24: LowSpace with healthy index & metadata headroom — browse + user delete allowed, NO new photos/auto-repair!
    Degraded,
    ReadOnly,
    RecoveryRequired,
    Corrupt
};

inline const char *galleryStateAscii(GalleryState st) {
    switch (st) {
        case GalleryState::Uninitialized:    return "UNINIT";
        case GalleryState::Empty:            return "EMPTY";
        case GalleryState::Ready:            return "READY";
        case GalleryState::DeleteOnly:       return "DELETE_ONLY";
        case GalleryState::Degraded:         return "DEGRADED";
        case GalleryState::ReadOnly:         return "READONLY";
        case GalleryState::RecoveryRequired: return "RECOVERY";
        case GalleryState::Corrupt:          return "CORRUPT";
        default:                             return "UNKNOWN";
    }
}

inline const char *galleryStateZh(GalleryState st) {
    switch (st) {
        case GalleryState::Uninitialized:    return "未初始化";
        case GalleryState::Empty:            return "空相册";
        case GalleryState::Ready:            return "正常";
        case GalleryState::DeleteOnly:       return "低空间(允许删除旧照释放空间)";
        case GalleryState::Degraded:         return "降级保护(保留照片，暂停修改)";
        case GalleryState::ReadOnly:         return "只读保护";
        case GalleryState::RecoveryRequired: return "等待恢复(现有照片已保留)";
        case GalleryState::Corrupt:          return "索引损坏(已暂停写入保护数据)";
        default:                             return "未知";
    }
}

enum class GalleryIndexHealth : uint8_t {
    Empty = 0,
    Ok,
    RecoveredFromBackup,
    MigratedFromLegacy,
    PrunedPartial,
    Corrupt
};

inline const char *galleryHealthAscii(GalleryIndexHealth h) {
    switch (h) {
        case GalleryIndexHealth::Empty:               return "EMPTY";
        case GalleryIndexHealth::Ok:                  return "OK";
        case GalleryIndexHealth::RecoveredFromBackup: return "RECOVERED_AB";
        case GalleryIndexHealth::MigratedFromLegacy:  return "MIGRATED";
        case GalleryIndexHealth::PrunedPartial:       return "PRUNED";
        case GalleryIndexHealth::Corrupt:             return "CORRUPT";
        default:                                      return "UNKNOWN";
    }
}

inline const char *galleryHealthZh(GalleryIndexHealth h) {
    switch (h) {
        case GalleryIndexHealth::Empty:               return "空相册";
        case GalleryIndexHealth::Ok:                  return "正常";
        case GalleryIndexHealth::RecoveredFromBackup: return "已从双份备份恢复";
        case GalleryIndexHealth::MigratedFromLegacy:  return "已迁移旧版相册";
        case GalleryIndexHealth::PrunedPartial:       return "已跳过损坏项";
        case GalleryIndexHealth::Corrupt:             return "索引异常";
        default:                                      return "未知";
    }
}

inline void formatGallerySlotPath(uint8_t physSlot, char out[32]) {
    std::snprintf(out, 32, "/polaroids/s%u.raw", unsigned(physSlot));
}

inline bool validateGalleryMetaInvariants(const GalleryMeta &m) {
    if (m.magic != GalleryMetaMagic || m.version != GalleryMetaVersion) return false;
    if (m.count > GalleryLogicalCap) return false;
    bool seen[GalleryPhysicalSlots]{};
    for (uint8_t i = 0; i < m.count; ++i) {
        const uint8_t p = m.order[i];
        if (p >= GalleryPhysicalSlots || seen[p]) return false;
        if (!m.slots[p].valid) return false;
        seen[p] = true;
    }
    for (uint8_t i = m.count; i < GalleryLogicalCap; ++i) {
        if (m.order[i] != GallerySlotNone) return false;
    }
    return true;
}

inline void serializeGalleryMeta(const GalleryMeta &m, uint8_t out[GalleryMetaBytes]) {
    std::memset(out, 0, GalleryMetaBytes);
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
    put32(out + 0, m.magic);
    put16(out + 4, m.version);
    out[6] = m.count;
    out[7] = 0u;
    put32(out + 8, m.generation);
    put32(out + 12, m.totalShots);
    for (uint8_t i = 0; i < GalleryLogicalCap; ++i) out[16u + i] = m.order[i];
    for (uint8_t p = 0; p < GalleryPhysicalSlots; ++p) {
        uint8_t *sp = out + 28u + size_t(p) * 16u;
        put16(sp + 0, m.slots[p].year);
        sp[2] = m.slots[p].month;
        sp[3] = m.slots[p].day;
        sp[4] = m.slots[p].valid;
        sp[5] = m.slots[p].flags;
        sp[6] = 0u;
        sp[7] = 0u;
        put32(sp + 8, m.slots[p].shotNum);
        put32(sp + 12, m.slots[p].pixelCrc);
    }
    const uint32_t crc = galleryCrc32Bytes(out, GalleryMetaBytes - 4u);
    put32(out + GalleryMetaBytes - 4u, crc);
}

inline FileCheckResult deserializeGalleryMetaChecked(const uint8_t in[GalleryMetaBytes], GalleryMeta &out) {
    auto get16 = [](const uint8_t *p) -> uint16_t {
        return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
    };
    auto get32 = [](const uint8_t *p) -> uint32_t {
        return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
    };
    const uint32_t storedCrc = get32(in + GalleryMetaBytes - 4u);
    const uint32_t calcCrc = galleryCrc32Bytes(in, GalleryMetaBytes - 4u);
    if (storedCrc != calcCrc) return FileCheckResult::ChecksumMismatch;

    GalleryMeta m{};
    m.magic = get32(in + 0);
    m.version = get16(in + 4);
    if (m.magic != GalleryMetaMagic) return FileCheckResult::InvalidFormat;
    if (m.version > GalleryMetaVersion) return FileCheckResult::UnsupportedVersion;
    if (m.version == 0u) return FileCheckResult::InvalidFormat;

    m.count = in[6];
    m.generation = get32(in + 8);
    m.totalShots = get32(in + 12);
    for (uint8_t i = 0; i < GalleryLogicalCap; ++i) m.order[i] = in[16u + i];
    for (uint8_t p = 0; p < GalleryPhysicalSlots; ++p) {
        const uint8_t *sp = in + 28u + size_t(p) * 16u;
        m.slots[p].year = get16(sp + 0);
        m.slots[p].month = sp[2];
        m.slots[p].day = sp[3];
        m.slots[p].valid = sp[4];
        m.slots[p].flags = sp[5];
        m.slots[p].shotNum = get32(sp + 8);
        m.slots[p].pixelCrc = get32(sp + 12);
    }
    if (!validateGalleryMetaInvariants(m)) return FileCheckResult::InvalidFormat;
    out = m;
    return FileCheckResult::Valid;
}

inline bool deserializeGalleryMeta(const uint8_t in[GalleryMetaBytes], GalleryMeta &out) {
    return deserializeGalleryMetaChecked(in, out) == FileCheckResult::Valid;
}

// Wrap-safe generation comparison (handles uint32_t rollover cleanly!).
inline bool generationIsNewer(uint32_t a, uint32_t b) {
    return static_cast<int32_t>(a - b) > 0;
}

// Abstract filesystem interface for Polaroid Gallery (fault-injectable on host, FFat on ESP32-S3).
class IGalleryFS {
public:
    virtual ~IGalleryFS() = default;
    virtual bool exists(const char *path) = 0;
    virtual bool fileSize(const char *path, size_t &outSize) = 0;
    virtual size_t freeBytes() const = 0;
    virtual bool writeAll(const char *path, const uint8_t *data, size_t len) = 0;
    virtual bool readExact(const char *path, uint8_t *dst, size_t len) = 0;
    virtual size_t readUpTo(const char *path, uint8_t *dst, size_t maxLen) = 0;
    virtual bool remove(const char *path) = 0;

    // v43.9.2 (B22): Structured status, streaming CRC & read-only enforcement hooks.
    // Default probeExists performs a bounded 2nd exists() check to guard against 1-shot boolean glitches
    // without calling fileSize()/statFile() (preventing mutual recursion in subclasses).
    virtual FileCheckResult probeExists(const char *path) {
        if (!path) return FileCheckResult::InvalidFormat;
        if (exists(path)) return FileCheckResult::Valid;
        if (exists(path)) return FileCheckResult::Valid;
        return FileCheckResult::NotFound;
    }
    virtual FileCheckResult statFile(const char *path, size_t &outSize) {
        outSize = 0u;
        const FileCheckResult ex = probeExists(path);
        if (ex != FileCheckResult::Valid) return ex;
        return fileSize(path, outSize) ? FileCheckResult::Valid : FileCheckResult::IoError;
    }
    virtual FileCheckResult readExactChecked(const char *path, uint8_t *dst, size_t len) {
        if (!path || !dst || len == 0u) return FileCheckResult::InvalidFormat;
        size_t sz = 0u;
        const FileCheckResult st = statFile(path, sz);
        if (st != FileCheckResult::Valid) return st;
        if (sz != len) return FileCheckResult::InvalidSize;
        return readExact(path, dst, len) ? FileCheckResult::Valid : FileCheckResult::IoError;
    }
    virtual FileCheckResult readUpToChecked(const char *path, uint8_t *dst, size_t maxLen, size_t &outRead) {
        outRead = 0u;
        if (!path || !dst || maxLen == 0u) return FileCheckResult::InvalidFormat;
        const FileCheckResult ex = probeExists(path);
        if (ex != FileCheckResult::Valid) return ex;
        outRead = readUpTo(path, dst, maxLen);
        return (outRead > 0u) ? FileCheckResult::Valid : FileCheckResult::IoError;
    }
    // B15: Streaming CRC32 over an on-disk file without allocating a full 153.6 KB buffer!
    // Default implementation uses readExact fallback for simple mocks; FfatGalleryFS & FaultyGalleryFS stream in chunks.
    virtual FileCheckResult computeFileCrc32Stream(const char *path, size_t expectedSize, uint32_t &outCrc,
                                                   void (*yieldCb)() = nullptr) {
        (void)yieldCb;
        outCrc = 0u;
        size_t sz = 0u;
        const FileCheckResult st = statFile(path, sz);
        if (st != FileCheckResult::Valid) return st;
        if (sz != expectedSize) return FileCheckResult::InvalidSize;
        uint8_t *tmp = static_cast<uint8_t *>(std::malloc(expectedSize));
        if (!tmp) return FileCheckResult::OutOfMemory;
        const bool ok = readExact(path, tmp, expectedSize);
        if (ok) outCrc = galleryCrc32Bytes(tmp, expectedSize);
        std::free(tmp);
        return ok ? FileCheckResult::Valid : FileCheckResult::IoError;
    }
    virtual bool isReadOnly() const { return false; }
};

// Host-testable & ESP32-S3 production Polaroid Gallery Index & Transaction Manager.
class GalleryIndexManager {
public:
    static constexpr const char *MetaPathA  = "/polaroids/meta_a.bin";
    static constexpr const char *MetaPathB  = "/polaroids/meta_b.bin";
    static constexpr const char *LegacyMeta = "/polaroids/meta.bin";
    static constexpr uint32_t LegacyMagic6  = 0x504F4C37u; // "POL7"
    static constexpr uint32_t LegacyMagic12 = 0x504F4C3Au; // "POL:"
    static constexpr size_t SaveHeadroomBytes = 32768u;
    static constexpr size_t DeleteMetaHeadroomBytes = 4096u; // Allows photo delete in LowSpace if >= 4KB+240B free!

    void resetMemory() {
        meta = GalleryMeta{};
        backupMeta = GalleryMeta{};
        hasBackupMeta = false;
        bothMetaValid = false;
        inFallbackMode = false;
        missingPeerMeta = false;
        hasIoOrVersionUncertainty = false;
        activeSlotB = false;
        state = GalleryState::Uninitialized;
        health = GalleryIndexHealth::Empty;
        corruptSlotMask = 0u;
        uncertainSlotMask = 0u;
        totalPhotoReadFailures = 0u;
        transientPhotoReadFailures = 0u;
        orphanPhotoCount = 0u;
        pendingDeleteCleanupMask = 0u;
        pendingIndeterminate = false;
        hasPendingSaveTx = false;
        pendingSaveTx = GallerySaveTxRecord{};
        for (uint8_t p = 0u; p < GalleryPhysicalSlots; ++p) {
            hasDeleteRecord[p] = false;
            deleteRecords[p] = GalleryDeleteRecord{};
        }
        lastCommit = CommitResult::Success;
        lastFail = GalleryFailReason::None;
        lastMetaStatusA = FileCheckResult::NotFound;
        lastMetaStatusB = FileCheckResult::NotFound;
    }

    // B12, B13, B17, B21, B22, B24, B25, B26, B27, B28: Fast, strictly NON-DESTRUCTIVE boot load & recovery!
    // NEVER deletes valid or uncertain user photos during startup recovery!
    bool loadAndRecover(IGalleryFS &fs, RecoveryMode mode = RecoveryMode::RepairAllowed) {
        resetMemory();
        const bool fsRO = fs.isReadOnly();
        const bool allowRepair = (mode == RecoveryMode::RepairAllowed) && !fsRO;
        const bool allowDeleteOnly = (mode == RecoveryMode::DeleteOnly) && !fsRO;

        const MetaInspect inspA = inspectMetaFile(fs, MetaPathA);
        const MetaInspect inspB = inspectMetaFile(fs, MetaPathB);
        lastMetaStatusA = inspA.status;
        lastMetaStatusB = inspB.status;

        const bool okA = (inspA.status == FileCheckResult::Valid);
        const bool okB = (inspB.status == FileCheckResult::Valid);
        const bool hadMetaTransient = isTransientOrUncertainCheck(inspA.status) || isTransientOrUncertainCheck(inspB.status);
        const bool hadUnsupportedVer = (inspA.status == FileCheckResult::UnsupportedVersion) ||
                                       (inspB.status == FileCheckResult::UnsupportedVersion);

        // B26: Inspect durable save transaction record (/polaroids/tx_save.bin; 0 reads when NotFound!)
        bool hadSaveTxAnomaly = false;
        {
            GallerySaveTxRecord txRec{};
            const FileCheckResult txSt = inspectSaveTxFile(fs, txRec);
            if (txSt == FileCheckResult::Valid) {
                hasPendingSaveTx = true;
                pendingSaveTx = txRec;
            } else if (txSt != FileCheckResult::NotFound) {
                hadSaveTxAnomaly = true;
            }
        }

        // B27: Inspect durable per-slot deletion records (/polaroids/del_s0..12.bin; 0 reads when NotFound!)
        bool hadDeleteAnomaly = false;
        for (uint8_t p = 0u; p < GalleryPhysicalSlots; ++p) {
            GalleryDeleteRecord delRec{};
            const FileCheckResult dSt = inspectDeleteRecordFile(fs, p, delRec);
            if (dSt == FileCheckResult::Valid) {
                hasDeleteRecord[p] = true;
                deleteRecords[p] = delRec;
                pendingDeleteCleanupMask |= uint16_t(1u << p);
            } else if (dSt != FileCheckResult::NotFound) {
                hadDeleteAnomaly = true;
            }
        }

        if (okA || okB) {
            bool primaryIsB = false;
            GalleryMeta prim{}, back{};
            bool hasBack = false;
            if (okA && okB) {
                if (generationIsNewer(inspB.meta.generation, inspA.meta.generation)) {
                    prim = inspB.meta; back = inspA.meta; primaryIsB = true; hasBack = true;
                } else {
                    prim = inspA.meta; back = inspB.meta; primaryIsB = false; hasBack = true;
                }
            } else if (okA) {
                prim = inspA.meta; primaryIsB = false;
            } else {
                prim = inspB.meta; primaryIsB = true;
            }

            // B27: Apply identity-bound durable deletion records BEFORE validating active slots!
            // Guarantees a confirmed-deleted photo can NEVER resurrect even if physical remove() failed
            // AND the newest index was later corrupted or lost!
            const uint8_t origPrimCount = prim.count;
            const uint8_t primDeletedFiltered = applyCommittedDeletesToMeta(prim);
            if (hasBack) (void)applyCommittedDeletesToMeta(back);

            uint16_t primBadMask = 0u;
            uint16_t primUncertainMask = 0u;
            bool primSlotIo = false;
            GalleryMeta primClean = inspectReferencedSlots(fs, prim, primBadMask, primUncertainMask, primSlotIo);
            bool fellBackToBackup = false;

            // If primary lost ALL remaining non-deleted photos definitively while backup has valid photos, fall back!
            if (hasBack && origPrimCount > primDeletedFiltered && prim.count > 0u && primClean.count == 0u && !primSlotIo) {
                uint16_t backBadMask = 0u;
                uint16_t backUncertainMask = 0u;
                bool backSlotIo = false;
                GalleryMeta backClean = inspectReferencedSlots(fs, back, backBadMask, backUncertainMask, backSlotIo);
                if (backClean.count > 0u) {
                    meta = backClean;
                    backupMeta = prim;
                    hasBackupMeta = true;
                    activeSlotB = !primaryIsB;
                    corruptSlotMask = backBadMask;
                    uncertainSlotMask = backUncertainMask;
                    fellBackToBackup = true;
                    primSlotIo = backSlotIo;
                }
            }

            if (!fellBackToBackup) {
                meta = primClean;
                if (hasBack) {
                    backupMeta = back;
                    hasBackupMeta = true;
                }
                activeSlotB = primaryIsB;
                corruptSlotMask = primBadMask;
                uncertainSlotMask = primUncertainMask;
            }

            bothMetaValid = (okA && okB && !fellBackToBackup);
            // B25: After generation 1, both A and B index files exist on disk; if one is completely missing
            // (NotFound) while generation > 1, treat as abnormal missing-peer-index fallback!
            missingPeerMeta = (okA != okB) && (meta.generation > 1u) && (!inspA.existsOnDisk || !inspB.existsOnDisk);
            inFallbackMode = fellBackToBackup || (okA != okB && inspA.existsOnDisk && inspB.existsOnDisk) || missingPeerMeta;

            // Section 8.3 & B25: On abnormal fallback (corrupt OR missing peer index), verify CRC of referenced
            // slots so an older backup index can NEVER present a recycled slot's newer photo under an old shotNum!
            bool fallbackCrcIo = false;
            if (inFallbackMode) {
                uint16_t crcMismatchMask = 0u;
                uint16_t crcUncertainMask = 0u;
                meta = verifyFallbackSlotCrcs(fs, meta, crcMismatchMask, crcUncertainMask, fallbackCrcIo);
                corruptSlotMask |= crcMismatchMask;
                uncertainSlotMask |= crcUncertainMask;
            }

            // B26: Reconcile durable save transaction record (/polaroids/tx_save.bin)
            if (hasPendingSaveTx) {
                const uint8_t txPhys = pendingSaveTx.physicalSlot;
                const bool txCommittedInMeta = isSlotInMeta(meta, txPhys) &&
                    ((meta.slots[txPhys].flags & GallerySlotFlagHasCrc) != 0u &&
                     meta.slots[txPhys].pixelCrc == pendingSaveTx.expectedPixelCrc);
                const bool txSupersededByMeta = !generationIsNewer(pendingSaveTx.targetGeneration, meta.generation) &&
                    isSlotInMeta(meta, txPhys);
                if (txCommittedInMeta || txSupersededByMeta) {
                    // Transaction already committed in active meta!
                    if (allowRepair) (void)fs.remove(GallerySaveTxPath);
                    hasPendingSaveTx = false;
                } else {
                    char txRawPath[32];
                    formatGallerySlotPath(txPhys, txRawPath);
                    size_t txRawSz = 0u;
                    const FileCheckResult txRawSt = fs.statFile(txRawPath, txRawSz);
                    if (txRawSt == FileCheckResult::NotFound) {
                        // Power cut BEFORE candidate frame file was created -> safe to clean prepared tx!
                        if (allowRepair) (void)fs.remove(GallerySaveTxPath);
                        hasPendingSaveTx = false;
                    } else if (isTransientOrUncertainCheck(txRawSt)) {
                        hadSaveTxAnomaly = true;
                    } else if (txRawSt == FileCheckResult::Valid && txRawSz != GalleryFrameBytes) {
                        // Proven partial/interrupted frame write (1%..99%) from this uncommitted tx ->
                        // NEVER enters formal album; clean partial file in RepairAllowed so a single power cut
                        // mid-write never permanently leaks the 13th physical slot on a 12-photo album!
                        if (allowRepair && !isSlotInMeta(meta, txPhys)) {
                            (void)fs.remove(txRawPath);
                            (void)fs.remove(GallerySaveTxPath);
                            hasPendingSaveTx = false;
                        }
                    } else if (txRawSt == FileCheckResult::Valid && txRawSz == GalleryFrameBytes) {
                        uint32_t diskCrc = 0u;
                        const FileCheckResult crcR = fs.computeFileCrc32Stream(txRawPath, GalleryFrameBytes, diskCrc, nullptr);
                        if (isTransientOrUncertainCheck(crcR)) {
                            hadSaveTxAnomaly = true;
                        } else if (crcR == FileCheckResult::Valid && diskCrc == pendingSaveTx.expectedPixelCrc) {
                            // 100% verified complete uncommitted candidate photo -> KEEP tx_save.bin & PROTECT!
                        } else if (crcR == FileCheckResult::Valid &&
                                   (meta.slots[txPhys].flags & GallerySlotFlagRetired) != 0u &&
                                   (meta.slots[txPhys].flags & GallerySlotFlagHasCrc) != 0u &&
                                   diskCrc == meta.slots[txPhys].pixelCrc) {
                            // Power cut after tx_save.bin before overwriting old retired file -> still old retired photo!
                            if (allowRepair) (void)fs.remove(GallerySaveTxPath);
                            hasPendingSaveTx = false;
                        } else {
                            // Corrupted/half-overwritten full-length frame -> leave flagged for recovery inspection
                            hadSaveTxAnomaly = true;
                        }
                    }
                }
            }

            // B27: Best-effort safe cleanup of committed deletion tombstones in RepairAllowed mode ONLY!
            pendingDeleteCleanupMask = 0u;
            for (uint8_t p = 0u; p < GalleryPhysicalSlots; ++p) {
                if (!hasDeleteRecord[p]) continue;
                const GalleryDeleteRecord &del = deleteRecords[p];
                char delPath[32];
                formatGalleryDeletePath(p, delPath);
                // If active meta has ALREADY moved past del.targetGalleryGen and reused slot p for a NEW photo,
                // never touch slot p's new photo; only clean the obsolete tombstone!
                if (generationIsNewer(meta.generation, del.targetGalleryGen) && isSlotInMeta(meta, p)) {
                    if (allowRepair) {
                        (void)fs.remove(delPath);
                        if (fs.probeExists(delPath) == FileCheckResult::NotFound) {
                            hasDeleteRecord[p] = false;
                            continue;
                        }
                    }
                    pendingDeleteCleanupMask |= uint16_t(1u << p);
                    continue;
                }
                const bool targetedByNewerSaveTx = hasPendingSaveTx && pendingSaveTx.physicalSlot == p &&
                                                   generationIsNewer(pendingSaveTx.targetGeneration, del.targetGalleryGen);
                char rawPath[32];
                formatGallerySlotPath(p, rawPath);
                size_t rawSz = 0u;
                const FileCheckResult rawSt = fs.statFile(rawPath, rawSz);
                if (rawSt == FileCheckResult::NotFound) {
                    if (allowRepair) {
                        (void)fs.remove(delPath);
                        if (fs.probeExists(delPath) == FileCheckResult::NotFound) {
                            hasDeleteRecord[p] = false;
                            continue;
                        }
                    }
                    pendingDeleteCleanupMask |= uint16_t(1u << p);
                } else if (rawSt == FileCheckResult::Valid && !targetedByNewerSaveTx && allowRepair && rawSz == GalleryFrameBytes) {
                    uint32_t diskCrc = 0u;
                    const FileCheckResult crcR = fs.computeFileCrc32Stream(rawPath, GalleryFrameBytes, diskCrc, nullptr);
                    if (crcR == FileCheckResult::Valid &&
                        ((del.flags & GalleryDeleteFlagHasCrc) != 0u && diskCrc == del.pixelCrc)) {
                        (void)fs.remove(rawPath);
                        if (fs.probeExists(rawPath) == FileCheckResult::NotFound) {
                            (void)fs.remove(delPath);
                            if (fs.probeExists(delPath) == FileCheckResult::NotFound) {
                                hasDeleteRecord[p] = false;
                                continue;
                            }
                        }
                    }
                    pendingDeleteCleanupMask |= uint16_t(1u << p);
                } else {
                    if (isTransientOrUncertainCheck(rawSt)) hadDeleteAnomaly = true;
                    pendingDeleteCleanupMask |= uint16_t(1u << p);
                }
            }

            // B21, B22, B25, B26: Classify ALL 13 physical slots non-destructively (verifies identity of ANY existing non-active file!).
            uint8_t recoverableOrphans = 0u;
            bool slotClassifyIo = false;
            for (uint8_t p = 0u; p < GalleryPhysicalSlots; ++p) {
                const PhysicalSlotState ps = classifyPhysicalSlot(fs, p);
                if (ps == PhysicalSlotState::RecoverableOrphan) ++recoverableOrphans;
                else if (ps == PhysicalSlotState::Unknown) slotClassifyIo = true;
            }
            orphanPhotoCount = recoverableOrphans;

            hasIoOrVersionUncertainty = hadMetaTransient || primSlotIo || fallbackCrcIo || slotClassifyIo ||
                                        hadUnsupportedVer || hadSaveTxAnomaly || hadDeleteAnomaly;

            // B21, B22, B25, B26 CRITICAL: Protect recoverable orphans/candidates regardless of whether both A/B
            // indices appear healthy (covers B26 power-cut after frame write AND B25 missing newest index!).
            // When mounted strictly ReadOnly / InspectOnly with healthy indices, report ReadOnly (still 0 writes &
            // orphanPhotoCount preserved for diagnostics!).
            if (hasIoOrVersionUncertainty || fellBackToBackup) {
                state = GalleryState::Degraded;
                health = GalleryIndexHealth::RecoveredFromBackup;
            } else if (!allowRepair && !allowDeleteOnly) {
                // B17: Physical ReadOnly / InspectOnly -> strictly 0 writes, browse only!
                state = GalleryState::ReadOnly;
                health = (corruptSlotMask != 0u) ? GalleryIndexHealth::PrunedPartial
                       : (meta.count == 0u ? GalleryIndexHealth::Empty : GalleryIndexHealth::Ok);
            } else if (recoverableOrphans > 0u) {
                state = GalleryState::Degraded;
                health = GalleryIndexHealth::RecoveredFromBackup;
            } else if (allowDeleteOnly) {
                // B24: LowSpace cold boot with healthy index & metadata headroom -> allow user photo deletion, block saves!
                state = GalleryState::DeleteOnly;
                health = (corruptSlotMask != 0u) ? GalleryIndexHealth::PrunedPartial
                       : (meta.count == 0u ? GalleryIndexHealth::Empty : GalleryIndexHealth::Ok);
            } else if (inFallbackMode) {
                // One A/B copy definitively corrupt/missing, ZERO recoverable orphans, zero transient errors -> safe to resume!
                health = (corruptSlotMask != 0u) ? GalleryIndexHealth::PrunedPartial : GalleryIndexHealth::RecoveredFromBackup;
                state = (meta.count == 0u) ? GalleryState::Empty : GalleryState::Ready;
            } else {
                health = (corruptSlotMask != 0u) ? GalleryIndexHealth::PrunedPartial
                       : (meta.count == 0u ? GalleryIndexHealth::Empty : GalleryIndexHealth::Ok);
                state = (meta.count == 0u) ? GalleryState::Empty : GalleryState::Ready;
            }
            return true;
        }

        // Neither meta_a nor meta_b is valid!
        // B12.5 & B13 Scenario A: If EITHER meta_a or meta_b exists (or hit transient I/O or newer version),
        // NEVER resurrect a stale legacy meta.bin and NEVER initialize as Empty!
        if (inspA.existsOnDisk || inspB.existsOnDisk || hadMetaTransient || hadUnsupportedVer || hadSaveTxAnomaly || hadDeleteAnomaly) {
            bool scanIo = false;
            orphanPhotoCount = countAllExistingPhotoFiles(fs, scanIo);
            hasIoOrVersionUncertainty = hadMetaTransient || scanIo || hadUnsupportedVer || hadSaveTxAnomaly || hadDeleteAnomaly;
            state = (hadMetaTransient || scanIo) ? GalleryState::RecoveryRequired : GalleryState::Corrupt;
            health = GalleryIndexHealth::Corrupt;
            return false;
        }

        // Both meta_a and meta_b are CONFIRMED NotFound -> check legacy meta.bin for non-destructive migration!
        const FileCheckResult legEx = fs.probeExists(LegacyMeta);
        if (isTransientOrUncertainCheck(legEx)) {
            hasIoOrVersionUncertainty = true;
            state = GalleryState::RecoveryRequired;
            health = GalleryIndexHealth::Corrupt;
            return false;
        }
        if (legEx == FileCheckResult::Valid) {
            // In DeleteOnly (LowSpace), do NOT spend space on automatic migration; load read-only until space frees!
            return tryMigrateLegacy(fs, allowRepair);
        }

        // B13 Scenarios B, C, D: No A/B meta and no legacy meta -> check whether ANY historical s*.raw photos exist!
        bool slotScanIo = false;
        uint8_t existingRaw = 0u;
        uint8_t validSizedRaw = 0u;
        scanAllPhysicalSlotsReadOnly(fs, existingRaw, validSizedRaw, slotScanIo);
        orphanPhotoCount = validSizedRaw;
        if (slotScanIo || existingRaw > 0u) {
            // Scenario B (photos exist without index) or Scenario D (cannot confirm absence) -> BLOCK overwrites!
            hasIoOrVersionUncertainty = slotScanIo;
            state = GalleryState::RecoveryRequired;
            health = GalleryIndexHealth::Corrupt;
            return false;
        }

        // Scenario C: Meta A, Meta B, LegacyMeta, AND all 13 physical slots are CONFIRMED NotFound -> clean empty album!
        if (allowRepair) state = GalleryState::Empty;
        else if (allowDeleteOnly) state = GalleryState::DeleteOnly;
        else state = GalleryState::ReadOnly;
        health = GalleryIndexHealth::Empty;
        return true;
    }

    // B24 (Section 8.6): Synchronizes gallery operational state with live StorageManager transitions (e.g. LowSpace -> Ready
    // after user deletes music or photos) WITHOUT requiring reboot/remount, while NEVER unlocking Degraded/Corrupt/RecoveryRequired!
    void syncStoragePolicy(const StorageManager &sm) {
        if (state == GalleryState::Uninitialized || state == GalleryState::Degraded ||
            state == GalleryState::RecoveryRequired || state == GalleryState::Corrupt || pendingIndeterminate) {
            return; // Gallery's own protection state takes strict precedence!
        }
        const StorageState st = sm.currentState();
        if (st == StorageState::Ready) {
            if (state == GalleryState::DeleteOnly || state == GalleryState::ReadOnly) {
                state = (meta.count == 0u) ? GalleryState::Empty : GalleryState::Ready;
            }
        } else if (st == StorageState::LowSpace) {
            if (sm.canDelete() && sm.canCommitMetadata(GalleryMetaBytes)) {
                state = GalleryState::DeleteOnly;
            } else {
                state = GalleryState::ReadOnly;
            }
        } else if (st == StorageState::ReadOnly || st == StorageState::RecoveryRequired) {
            state = GalleryState::ReadOnly;
        } else {
            state = GalleryState::Uninitialized;
        }
    }

    // B25 + B26 + B27: Unified retired-slot identity verification — ALWAYS verifies actual on-disk content
    // whenever a non-active physical file exists on disk (ZERO cost when non-active slots are NotFound!).
    PhysicalSlotState inspectRetiredSlotIdentity(IGalleryFS &fs, uint8_t physSlot,
                                                 const GallerySlotMeta &retiredMeta,
                                                 size_t fileSize, bool inBackup) const {
        char pth[32];
        formatGallerySlotPath(physSlot, pth);

        // 1. Check durable uncommitted save transaction FIRST (protects B26 even when new photo has IDENTICAL pixels,
        //    and persists across full-album recovery slot freeing where meta.generation advances by 1!)
        if (hasPendingSaveTx && pendingSaveTx.physicalSlot == physSlot && !isSlotInMeta(meta, physSlot)) {
            if (fileSize != GalleryFrameBytes) return PhysicalSlotState::Corrupt;
            uint32_t diskCrc = 0u;
            const FileCheckResult crcR = fs.computeFileCrc32Stream(pth, GalleryFrameBytes, diskCrc, nullptr);
            if (isTransientOrUncertainCheck(crcR)) return PhysicalSlotState::Unknown;
            if (crcR == FileCheckResult::Valid && diskCrc == pendingSaveTx.expectedPixelCrc) {
                return PhysicalSlotState::RecoverableOrphan;
            }
        }

        // 2. Unexpected size is never treated as Empty or ConfirmedRetired!
        if (fileSize != GalleryFrameBytes) {
            return PhysicalSlotState::Corrupt;
        }

        // 3. Check durable committed deletion record (B27: deleted photo MUST NOT become RecoverableOrphan!)
        if (hasDeleteRecord[physSlot]) {
            const GalleryDeleteRecord &del = deleteRecords[physSlot];
            uint32_t diskCrc = 0u;
            const FileCheckResult crcR = fs.computeFileCrc32Stream(pth, GalleryFrameBytes, diskCrc, nullptr);
            if (isTransientOrUncertainCheck(crcR)) return PhysicalSlotState::Unknown;
            if (crcR == FileCheckResult::Valid &&
                (del.flags & GalleryDeleteFlagHasCrc) != 0u && diskCrc == del.pixelCrc) {
                return PhysicalSlotState::ConfirmedRetired;
            }
            return PhysicalSlotState::RecoverableOrphan;
        }

        // 4. B25 identical-pixel protection: if the peer A/B index is completely MISSING after generation 1,
        // we cannot prove an unremoved non-deleted 153,600 B file wasn't written by the missing newer index!
        if (missingPeerMeta) {
            return PhysicalSlotState::RecoverableOrphan;
        }

        // 5. Require trusted CRC32 fingerprint proof (NEVER trust a retired flag or backup reference without
        // verifying the actual on-disk file content against its retired CRC fingerprint — closes B25 & B26!).
        bool hasTrustedFingerprint = false;
        uint32_t expectedRetiredCrc = 0u;
        if ((retiredMeta.flags & GallerySlotFlagRetired) != 0u &&
            (retiredMeta.flags & GallerySlotFlagHasCrc) != 0u) {
            hasTrustedFingerprint = true;
            expectedRetiredCrc = retiredMeta.pixelCrc;
        } else if (bothMetaValid && !inFallbackMode && inBackup &&
                   (backupMeta.slots[physSlot].flags & GallerySlotFlagHasCrc) != 0u) {
            // V43.9 / V43.9.1 upgrade compatibility: dual valid A/B indices without GallerySlotFlagRetired bit,
            // STILL verified against backupMeta's actual retired pixelCrc!
            hasTrustedFingerprint = true;
            expectedRetiredCrc = backupMeta.slots[physSlot].pixelCrc;
        }

        if (!hasTrustedFingerprint) {
            if (inBackup && inFallbackMode) return PhysicalSlotState::BackupReferenced;
            return PhysicalSlotState::RecoverableOrphan;
        }

        uint32_t diskCrc = 0u;
        const FileCheckResult crcRes = fs.computeFileCrc32Stream(pth, GalleryFrameBytes, diskCrc, nullptr);
        if (isTransientOrUncertainCheck(crcRes)) return PhysicalSlotState::Unknown;
        if (crcRes == FileCheckResult::Valid && diskCrc == expectedRetiredCrc) {
            return PhysicalSlotState::ConfirmedRetired;
        }
        return PhysicalSlotState::RecoverableOrphan;
    }

    // B21 + B25 + B26 + B27: Public physical slot state classifier — inspects active index, pending tx,
    // committed delete records, retired fingerprints, and actual on-disk file identity!
    PhysicalSlotState classifyPhysicalSlot(IGalleryFS &fs, uint8_t physSlot) const {
        if (physSlot >= GalleryPhysicalSlots) return PhysicalSlotState::Unknown;
        for (uint8_t i = 0u; i < meta.count; ++i) {
            if (meta.order[i] == physSlot) return PhysicalSlotState::Active;
        }
        if (pendingIndeterminate) return PhysicalSlotState::PendingTransaction;

        bool inBackup = false;
        if (hasBackupMeta) {
            for (uint8_t i = 0u; i < backupMeta.count; ++i) {
                if (backupMeta.order[i] == physSlot) {
                    inBackup = true;
                    break;
                }
            }
        }

        char pth[32];
        formatGallerySlotPath(physSlot, pth);
        size_t sz = 0u;
        const FileCheckResult st = fs.statFile(pth, sz);
        if (isTransientOrUncertainCheck(st)) {
            return PhysicalSlotState::Unknown;
        }
        if (st == FileCheckResult::NotFound) {
            if (inBackup && inFallbackMode) return PhysicalSlotState::BackupReferenced;
            return PhysicalSlotState::Empty;
        }
        if (st == FileCheckResult::Valid) {
            return inspectRetiredSlotIdentity(fs, physSlot, meta.slots[physSlot], sz, inBackup);
        }
        return PhysicalSlotState::Unknown;
    }

    // B29: Safe single-slot orphan/candidate restoration with full identity, permission, idempotency,
    // delete-tombstone, uncertainty, and full-album guards!
    CommitResult recoverSingleOrphanPhotoTx(IGalleryFS &fs, uint8_t physSlot,
                                            uint32_t expectedCrc = 0u,
                                            void (*yieldCb)() = nullptr) {
        if (fs.isReadOnly()) {
            lastFail = GalleryFailReason::ReadOnly;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        if (pendingIndeterminate || hasIoOrVersionUncertainty ||
            (state != GalleryState::Degraded && state != GalleryState::Ready && state != GalleryState::Empty)) {
            lastFail = GalleryFailReason::NotAllowed;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        if (physSlot >= GalleryPhysicalSlots) {
            lastFail = GalleryFailReason::NotAllowed;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        // Idempotent guard against duplicate restore clicks/retries (Section 11.3)!
        if (isSlotInMeta(meta, physSlot)) {
            lastFail = GalleryFailReason::AlreadyRestored;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        if (meta.count >= GalleryLogicalCap) {
            // Section 9.5 Case B: NEVER silently overwrite an existing formal photo!
            lastFail = GalleryFailReason::AlbumFull;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        if (fs.freeBytes() < GalleryMetaBytes + DeleteMetaHeadroomBytes) {
            lastFail = GalleryFailReason::LowSpace;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }

        char pth[32];
        formatGallerySlotPath(physSlot, pth);
        size_t sz = 0u;
        const FileCheckResult st = fs.statFile(pth, sz);
        if (st != FileCheckResult::Valid || sz != GalleryFrameBytes) {
            lastFail = isTransientOrUncertainCheck(st) ? GalleryFailReason::WriteFailed : GalleryFailReason::NotAllowed;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }

        uint32_t crc = 0u;
        const FileCheckResult crcR = fs.computeFileCrc32Stream(pth, GalleryFrameBytes, crc, yieldCb);
        if (crcR != FileCheckResult::Valid) {
            lastFail = GalleryFailReason::WriteFailed;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        if (expectedCrc != 0u && crc != expectedCrc) {
            lastFail = GalleryFailReason::TokenMismatch;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        // B27 + Section 9.5 Case D: Confirmed-deleted photo MUST NEVER be adopted back into formal album!
        if (hasDeleteRecord[physSlot] &&
            (deleteRecords[physSlot].flags & GalleryDeleteFlagHasCrc) != 0u &&
            deleteRecords[physSlot].pixelCrc == crc) {
            lastFail = GalleryFailReason::DeletedPhoto;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        if (classifyPhysicalSlot(fs, physSlot) != PhysicalSlotState::RecoverableOrphan) {
            lastFail = GalleryFailReason::NotAllowed;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }

        GalleryMeta next = meta;
        for (int i = int(next.count); i > 0; --i) next.order[i] = next.order[i - 1];
        next.order[0] = physSlot;
        ++next.count;
        next.slots[physSlot] = GallerySlotMeta{};
        next.slots[physSlot].valid = 1u;
        next.slots[physSlot].flags = uint8_t(GallerySlotFlagHasCrc | GallerySlotFlagRecovered);
        next.slots[physSlot].pixelCrc = crc;

        // Only populate date/shotNum if backed by a verified matching uncommitted tx_save.bin; otherwise STRICTLY 0 ("未知")!
        const bool matchedTrustedTx = hasPendingSaveTx && pendingSaveTx.physicalSlot == physSlot &&
                                      !isSlotInMeta(meta, physSlot) &&
                                      pendingSaveTx.expectedPixelCrc == crc;
        if (matchedTrustedTx) {
            next.slots[physSlot].year = pendingSaveTx.year;
            next.slots[physSlot].month = pendingSaveTx.month;
            next.slots[physSlot].day = pendingSaveTx.day;
            next.slots[physSlot].shotNum = pendingSaveTx.shotNumber;
            if (pendingSaveTx.shotNumber > next.totalShots) next.totalShots = pendingSaveTx.shotNumber;
        }
        next.generation += 1u;

        const CommitResult cr = commitMetaAB(fs, next);
        if (cr == CommitResult::Success) {
            if (matchedTrustedTx) {
                (void)fs.remove(GallerySaveTxPath);
                hasPendingSaveTx = false;
            }
            corruptSlotMask &= uint16_t(~(1u << physSlot));
            uncertainSlotMask &= uint16_t(~(1u << physSlot));
            // Refresh peer-missing & fallback flags now that a fresh A/B commit succeeded!
            inFallbackMode = false;
            missingPeerMeta = false;
            uint8_t remOrphans = 0u;
            for (uint8_t p = 0u; p < GalleryPhysicalSlots; ++p) {
                if (classifyPhysicalSlot(fs, p) == PhysicalSlotState::RecoverableOrphan) ++remOrphans;
            }
            orphanPhotoCount = remOrphans;
            state = (remOrphans > 0u) ? GalleryState::Degraded : GalleryState::Ready;
            health = (remOrphans > 0u) ? GalleryIndexHealth::RecoveredFromBackup : GalleryIndexHealth::Ok;
            lastFail = GalleryFailReason::None;
        } else if (cr == CommitResult::Indeterminate) {
            pendingIndeterminate = true;
            ++indeterminateTxCount;
            state = GalleryState::RecoveryRequired;
            lastFail = GalleryFailReason::Indeterminate;
        } else {
            lastFail = GalleryFailReason::CommitFailed;
        }
        return cr;
    }

    // B21 + B29: Batch non-destructive adoption of all RecoverableOrphan photos that fit in remaining slots!
    CommitResult recoverOrphanPhotosTx(IGalleryFS &fs, void (*yieldCb)() = nullptr) {
        if (fs.isReadOnly()) {
            lastFail = GalleryFailReason::ReadOnly;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        if (pendingIndeterminate || hasIoOrVersionUncertainty ||
            (state != GalleryState::Degraded && state != GalleryState::Ready && state != GalleryState::Empty)) {
            lastFail = GalleryFailReason::NotAllowed;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        if (meta.count >= GalleryLogicalCap) {
            lastFail = GalleryFailReason::AlbumFull;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        if (fs.freeBytes() < GalleryMetaBytes + DeleteMetaHeadroomBytes) {
            lastFail = GalleryFailReason::LowSpace;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        GalleryMeta next = meta;
        uint8_t adopted = 0u;
        bool adoptedTx = false;
        uint16_t adoptedMask = 0u;
        for (uint8_t p = 0u; p < GalleryPhysicalSlots && next.count < GalleryLogicalCap; ++p) {
            if (isSlotInMeta(next, p)) continue;
            if (classifyPhysicalSlot(fs, p) != PhysicalSlotState::RecoverableOrphan) continue;
            char pth[32];
            formatGallerySlotPath(p, pth);
            uint32_t crc = 0u;
            const FileCheckResult r = fs.computeFileCrc32Stream(pth, GalleryFrameBytes, crc, yieldCb);
            if (r != FileCheckResult::Valid) continue;
            if (hasDeleteRecord[p] &&
                (deleteRecords[p].flags & GalleryDeleteFlagHasCrc) != 0u &&
                deleteRecords[p].pixelCrc == crc) {
                continue;
            }
            for (int i = int(next.count); i > 0; --i) next.order[i] = next.order[i - 1];
            next.order[0] = p;
            ++next.count;
            next.slots[p] = GallerySlotMeta{};
            next.slots[p].valid = 1u;
            next.slots[p].flags = uint8_t(GallerySlotFlagHasCrc | GallerySlotFlagRecovered);
            next.slots[p].pixelCrc = crc;
            if (hasPendingSaveTx && pendingSaveTx.physicalSlot == p &&
                !isSlotInMeta(meta, p) &&
                pendingSaveTx.expectedPixelCrc == crc) {
                next.slots[p].year = pendingSaveTx.year;
                next.slots[p].month = pendingSaveTx.month;
                next.slots[p].day = pendingSaveTx.day;
                next.slots[p].shotNum = pendingSaveTx.shotNumber;
                if (pendingSaveTx.shotNumber > next.totalShots) next.totalShots = pendingSaveTx.shotNumber;
                adoptedTx = true;
            }
            adoptedMask |= uint16_t(1u << p);
            ++adopted;
        }
        if (adopted == 0u) {
            lastFail = GalleryFailReason::None;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        next.generation += 1u;
        const CommitResult cr = commitMetaAB(fs, next);
        if (cr == CommitResult::Success) {
            if (adoptedTx) {
                (void)fs.remove(GallerySaveTxPath);
                hasPendingSaveTx = false;
            }
            corruptSlotMask &= uint16_t(~adoptedMask);
            uncertainSlotMask &= uint16_t(~adoptedMask);
            inFallbackMode = false;
            missingPeerMeta = false;
            uint8_t remOrphans = 0u;
            for (uint8_t p = 0u; p < GalleryPhysicalSlots; ++p) {
                if (classifyPhysicalSlot(fs, p) == PhysicalSlotState::RecoverableOrphan) ++remOrphans;
            }
            orphanPhotoCount = remOrphans;
            state = (remOrphans > 0u) ? GalleryState::Degraded : GalleryState::Ready;
            health = (remOrphans > 0u) ? GalleryIndexHealth::RecoveredFromBackup : GalleryIndexHealth::Ok;
            lastFail = GalleryFailReason::None;
        } else if (cr == CommitResult::Indeterminate) {
            pendingIndeterminate = true;
            ++indeterminateTxCount;
            state = GalleryState::RecoveryRequired;
            lastFail = GalleryFailReason::Indeterminate;
        } else {
            lastFail = GalleryFailReason::CommitFailed;
        }
        return cr;
    }

    // B13 + B14 + B15 + B21 + B26: Transactional save with durable 44B tx_save.bin, safe slot classification,
    // streaming pixel CRC32 verification, and explicit CommitResult (Success / Failed / Indeterminate).
    CommitResult savePhotoTx(IGalleryFS &fs, const uint16_t *pixels, uint16_t year, uint8_t month, uint8_t day,
                             uint8_t *outPhysSlot = nullptr, void (*yieldCb)() = nullptr) {
        if (!pixels || !canSave() || fs.isReadOnly()) {
            lastFail = fs.isReadOnly() ? GalleryFailReason::ReadOnly : GalleryFailReason::NotAllowed;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        if (fs.freeBytes() < GalleryFrameBytes + SaveHeadroomBytes) {
            lastFail = GalleryFailReason::LowSpace;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }

        const uint8_t newPhys = pickSafePhysicalSlot(fs);
        if (newPhys >= GalleryPhysicalSlots) {
            lastFail = GalleryFailReason::NoSafeSlot;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }

        char newPath[32];
        formatGallerySlotPath(newPhys, newPath);
        const uint32_t pixCrc = galleryCrc32Bytes(pixels, GalleryFrameBytes);

        // B27: Before reusing a previously deleted slot for a NEW photo, ensure any prior del_s{newPhys}.bin
        // is cleanly removed so old delete tombstones NEVER collide with the new photo!
        char priorDelPath[32];
        formatGalleryDeletePath(newPhys, priorDelPath);
        const FileCheckResult priorDelEx = fs.probeExists(priorDelPath);
        if (isTransientOrUncertainCheck(priorDelEx)) {
            lastFail = GalleryFailReason::WriteFailed;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        if (priorDelEx == FileCheckResult::Valid) {
            if (fs.probeExists(newPath) == FileCheckResult::Valid) (void)fs.remove(newPath);
            (void)fs.remove(priorDelPath);
            if (fs.probeExists(priorDelPath) != FileCheckResult::NotFound) {
                lastFail = GalleryFailReason::WriteFailed;
                lastCommit = CommitResult::Failed;
                return CommitResult::Failed;
            }
            hasDeleteRecord[newPhys] = false;
            pendingDeleteCleanupMask &= uint16_t(~(1u << newPhys));
        }

        const uint8_t evictCandidate = (meta.count >= GalleryLogicalCap) ? meta.order[GalleryLogicalCap - 1u] : GallerySlotNone;

        // Step 0 (B26): Persist & verify 44-byte save transaction record BEFORE writing pixels!
        // Ensures even an identical-pixel candidate photo written into a previously retired slot is recognized
        // as an uncommitted candidate (NOT ConfirmedRetired!) if power cuts before index commit!
        GallerySaveTxRecord txRec{};
        txRec.phase = static_cast<uint8_t>(PhotoTxPhase::Prepared);
        txRec.physicalSlot = newPhys;
        txRec.baseGeneration = meta.generation;
        txRec.targetGeneration = meta.generation + 1u;
        txRec.shotNumber = meta.totalShots + 1u;
        txRec.expectedPixelCrc = pixCrc;
        txRec.expectedBytes = GalleryFrameBytes;
        txRec.year = year;
        txRec.month = month;
        txRec.day = day;
        txRec.evictedSlot = evictCandidate;
        txRec.flags = 1u;
        txRec.evictedPixelCrc = (evictCandidate < GalleryPhysicalSlots) ? meta.slots[evictCandidate].pixelCrc : 0u;
        {
            const CommitResult txWr = writeAndVerifySaveTx(fs, txRec);
            if (txWr != CommitResult::Success) {
                if (txWr == CommitResult::Indeterminate) {
                    pendingIndeterminate = true;
                    ++indeterminateTxCount;
                    state = GalleryState::RecoveryRequired;
                    lastFail = GalleryFailReason::Indeterminate;
                    lastCommit = CommitResult::Indeterminate;
                    return CommitResult::Indeterminate;
                }
                if (fs.probeExists(GallerySaveTxPath) == FileCheckResult::Valid) (void)fs.remove(GallerySaveTxPath);
                lastFail = GalleryFailReason::WriteFailed;
                lastCommit = CommitResult::Failed;
                return CommitResult::Failed;
            }
        }

        // Step 1: Write candidate photo into a confirmed Empty or ConfirmedRetired slot
        if (!fs.writeAll(newPath, reinterpret_cast<const uint8_t *>(pixels), GalleryFrameBytes)) {
            if (fs.probeExists(newPath) == FileCheckResult::Valid) (void)fs.remove(newPath);
            if (fs.probeExists(GallerySaveTxPath) == FileCheckResult::Valid) (void)fs.remove(GallerySaveTxPath);
            lastFail = GalleryFailReason::WriteFailed;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }

        // Step 2: Verify actual on-disk size
        size_t actualSz = 0u;
        if (fs.statFile(newPath, actualSz) != FileCheckResult::Valid || actualSz != GalleryFrameBytes) {
            if (fs.probeExists(newPath) == FileCheckResult::Valid) (void)fs.remove(newPath);
            if (fs.probeExists(GallerySaveTxPath) == FileCheckResult::Valid) (void)fs.remove(GallerySaveTxPath);
            lastFail = GalleryFailReason::WriteFailed;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }

        // Step 3 (B15): Full streaming read-back CRC32 verification of actual on-disk file content!
        uint32_t diskCrc = 0u;
        const FileCheckResult crcRes = fs.computeFileCrc32Stream(newPath, GalleryFrameBytes, diskCrc, yieldCb);
        if (crcRes != FileCheckResult::Valid || diskCrc != pixCrc) {
            if (fs.probeExists(newPath) == FileCheckResult::Valid) (void)fs.remove(newPath);
            if (fs.probeExists(GallerySaveTxPath) == FileCheckResult::Valid) (void)fs.remove(GallerySaveTxPath);
            lastFail = (crcRes == FileCheckResult::Valid) ? GalleryFailReason::CrcMismatch : GalleryFailReason::WriteFailed;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }

        // Step 4: Build candidate metadata WITHOUT mutating live `meta` until A/B commit confirms!
        GalleryMeta next = meta;
        uint8_t evictedPhys = GallerySlotNone;
        if (next.count >= GalleryLogicalCap) {
            evictedPhys = next.order[GalleryLogicalCap - 1u];
            if (evictedPhys < GalleryPhysicalSlots) {
                const uint32_t retiredCrc = next.slots[evictedPhys].pixelCrc;
                const uint8_t retiredHasCrc = uint8_t(next.slots[evictedPhys].flags & GallerySlotFlagHasCrc);
                next.slots[evictedPhys] = GallerySlotMeta{};
                next.slots[evictedPhys].flags = uint8_t(GallerySlotFlagRetired | retiredHasCrc);
                next.slots[evictedPhys].pixelCrc = retiredCrc;
            }
            for (int i = int(GalleryLogicalCap) - 1; i > 0; --i) {
                next.order[i] = next.order[i - 1];
            }
            next.count = GalleryLogicalCap;
        } else {
            for (int i = int(next.count); i > 0; --i) {
                next.order[i] = next.order[i - 1];
            }
            ++next.count;
        }
        next.order[0] = newPhys;
        next.totalShots += 1u;
        next.generation += 1u;
        next.slots[newPhys].year = year;
        next.slots[newPhys].month = month;
        next.slots[newPhys].day = day;
        next.slots[newPhys].valid = 1u;
        next.slots[newPhys].flags = GallerySlotFlagHasCrc;
        next.slots[newPhys].shotNum = next.totalShots;
        next.slots[newPhys].pixelCrc = pixCrc;

        // Step 5 (B14): Commit inactive A/B metadata and verify exact read-back!
        const CommitResult cr = commitMetaAB(fs, next);
        if (cr == CommitResult::Failed) {
            if (fs.probeExists(newPath) == FileCheckResult::Valid) (void)fs.remove(newPath);
            if (fs.probeExists(GallerySaveTxPath) == FileCheckResult::Valid) (void)fs.remove(GallerySaveTxPath);
            lastFail = GalleryFailReason::CommitFailed;
            return CommitResult::Failed;
        }
        if (cr == CommitResult::Indeterminate) {
            hasPendingSaveTx = true;
            pendingSaveTx = txRec;
            pendingIndeterminate = true;
            ++indeterminateTxCount;
            state = GalleryState::RecoveryRequired;
            lastFail = GalleryFailReason::Indeterminate;
            return CommitResult::Indeterminate;
        }

        // CommitResult::Success -> confirmed committed! Reclaim evicted oldest slot & tx_save.bin!
        corruptSlotMask &= uint16_t(~(1u << newPhys));
        uncertainSlotMask &= uint16_t(~(1u << newPhys));
        if (evictedPhys < GalleryPhysicalSlots && evictedPhys != newPhys) {
            corruptSlotMask &= uint16_t(~(1u << evictedPhys));
            uncertainSlotMask &= uint16_t(~(1u << evictedPhys));
            char evPath[32];
            formatGallerySlotPath(evictedPhys, evPath);
            if (fs.probeExists(evPath) == FileCheckResult::Valid) (void)fs.remove(evPath);
        }
        if (fs.probeExists(GallerySaveTxPath) == FileCheckResult::Valid) (void)fs.remove(GallerySaveTxPath);
        hasPendingSaveTx = false;
        inFallbackMode = false;
        missingPeerMeta = false;
        state = GalleryState::Ready;
        health = GalleryIndexHealth::Ok;
        lastFail = GalleryFailReason::None;
        if (outPhysSlot) *outPhysSlot = newPhys;
        return CommitResult::Success;
    }

    // Backwards-compatible bool wrapper (true ONLY on confirmed CommitResult::Success).
    bool savePhoto(IGalleryFS &fs, const uint16_t *pixels, uint16_t year, uint8_t month, uint8_t day,
                   uint8_t *outPhysSlot = nullptr, void (*yieldCb)() = nullptr) {
        return savePhotoTx(fs, pixels, year, month, day, outPhysSlot, yieldCb) == CommitResult::Success;
    }

    // B13 + B14 + B16 + B24 + B27 + B29: Transactional O(1) delete with durable identity-bound 36B
    // /polaroids/del_s{p}.bin tombstone so a deleted photo can NEVER resurrect after failed physical
    // cleanup + latest index corruption/loss!
    CommitResult deletePhotoTx(IGalleryFS &fs, uint8_t logicalIdx, uint8_t *outRemovedPhys = nullptr) {
        const bool allowNormalDel = canDelete();
        const bool allowRecoverySpaceDel = canFreeSlotForRecovery();
        if ((!allowNormalDel && !allowRecoverySpaceDel) || fs.isReadOnly() || logicalIdx >= meta.count) {
            lastFail = fs.isReadOnly() ? GalleryFailReason::ReadOnly : GalleryFailReason::NotAllowed;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        if (fs.freeBytes() < GalleryMetaBytes + DeleteMetaHeadroomBytes) {
            lastFail = GalleryFailReason::LowSpace;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        const uint8_t dropPhys = meta.order[logicalIdx];
        if (dropPhys >= GalleryPhysicalSlots) {
            lastFail = GalleryFailReason::NotAllowed;
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }

        const bool wasDeleteOnly = (state == GalleryState::DeleteOnly);
        const bool wasRecoverySpaceDel = !allowNormalDel && allowRecoverySpaceDel;

        // Gather exact identity of photo being deleted (compute CRC on the fly for legacy no-CRC photos!)
        uint32_t dropCrc = meta.slots[dropPhys].pixelCrc;
        bool dropHasCrc = (meta.slots[dropPhys].flags & GallerySlotFlagHasCrc) != 0u;
        char dropPath[32];
        formatGallerySlotPath(dropPhys, dropPath);
        if (!dropHasCrc) {
            uint32_t computedCrc = 0u;
            if (fs.computeFileCrc32Stream(dropPath, GalleryFrameBytes, computedCrc, nullptr) == FileCheckResult::Valid) {
                dropCrc = computedCrc;
                dropHasCrc = true;
            }
        }

        // Step 1 (B27): Persist & readback-verify identity-bound 36B /polaroids/del_s{dropPhys}.bin BEFORE commitMetaAB!
        GalleryDeleteRecord delRec{};
        delRec.state = static_cast<uint8_t>(GalleryDeleteState::Committed);
        delRec.physicalSlot = dropPhys;
        delRec.shotNumber = meta.slots[dropPhys].shotNum;
        delRec.slotGeneration = meta.generation;
        delRec.targetGalleryGen = meta.generation + 1u;
        delRec.pixelCrc = dropCrc;
        delRec.flags = dropHasCrc ? GalleryDeleteFlagHasCrc : 0u;

        char delPath[32];
        formatGalleryDeletePath(dropPhys, delPath);
        {
            const CommitResult delWr = writeAndVerifyDeleteRecord(fs, delRec);
            if (delWr == CommitResult::Indeterminate) {
                pendingIndeterminate = true;
                ++indeterminateTxCount;
                state = GalleryState::RecoveryRequired;
                lastFail = GalleryFailReason::Indeterminate;
                lastCommit = CommitResult::Indeterminate;
                return CommitResult::Indeterminate;
            }
            if (delWr != CommitResult::Success) {
                if (fs.probeExists(delPath) == FileCheckResult::Valid) (void)fs.remove(delPath);
                lastFail = GalleryFailReason::WriteFailed;
                lastCommit = CommitResult::Failed;
                return CommitResult::Failed;
            }
        }

        // Step 2: Build post-delete candidate metadata
        GalleryMeta next = meta;
        for (uint8_t i = logicalIdx; i + 1u < next.count; ++i) {
            next.order[i] = next.order[i + 1u];
        }
        next.order[next.count - 1u] = GallerySlotNone;
        --next.count;
        next.slots[dropPhys] = GallerySlotMeta{};
        next.slots[dropPhys].flags = uint8_t(GallerySlotFlagRetired | (dropHasCrc ? GallerySlotFlagHasCrc : 0u));
        next.slots[dropPhys].pixelCrc = dropCrc;
        next.generation += 1u;

        // Step 3: Commit inactive A/B metadata and verify readback!
        const CommitResult cr = commitMetaAB(fs, next);
        if (cr == CommitResult::Failed) {
            // Roll back del_s{dropPhys}.bin so we NEVER return Failed while leaving an active tombstone on disk!
            (void)fs.remove(delPath);
            if (fs.probeExists(delPath) != FileCheckResult::NotFound) {
                pendingIndeterminate = true;
                ++indeterminateTxCount;
                state = GalleryState::RecoveryRequired;
                lastFail = GalleryFailReason::Indeterminate;
                lastCommit = CommitResult::Indeterminate;
                return CommitResult::Indeterminate;
            }
            lastFail = GalleryFailReason::CommitFailed;
            return CommitResult::Failed;
        }
        if (cr == CommitResult::Indeterminate) {
            hasDeleteRecord[dropPhys] = true;
            deleteRecords[dropPhys] = delRec;
            pendingDeleteCleanupMask |= uint16_t(1u << dropPhys);
            pendingIndeterminate = true;
            ++indeterminateTxCount;
            state = GalleryState::RecoveryRequired;
            lastFail = GalleryFailReason::Indeterminate;
            return CommitResult::Indeterminate;
        }

        // Step 4: Confirmed committed -> clear any stale corruption/uncertainty bit on deleted slot & remove physical file!
        corruptSlotMask &= uint16_t(~(1u << dropPhys));
        uncertainSlotMask &= uint16_t(~(1u << dropPhys));
        if (fs.probeExists(dropPath) == FileCheckResult::Valid) (void)fs.remove(dropPath);

        if (fs.probeExists(dropPath) == FileCheckResult::NotFound) {
            // Physical file confirmed gone -> safe to remove tombstone!
            (void)fs.remove(delPath);
            if (fs.probeExists(delPath) == FileCheckResult::NotFound) {
                hasDeleteRecord[dropPhys] = false;
                pendingDeleteCleanupMask &= uint16_t(~(1u << dropPhys));
            } else {
                hasDeleteRecord[dropPhys] = true;
                deleteRecords[dropPhys] = delRec;
                pendingDeleteCleanupMask |= uint16_t(1u << dropPhys);
            }
        } else {
            // Physical cleanup failed -> KEEP del_s{dropPhys}.bin so reboot/fallback can NEVER resurrect this photo!
            hasDeleteRecord[dropPhys] = true;
            deleteRecords[dropPhys] = delRec;
            pendingDeleteCleanupMask |= uint16_t(1u << dropPhys);
        }

        if (wasRecoverySpaceDel) {
            // Stay Degraded until waiting orphan photo(s) are recovered!
            state = (orphanPhotoCount > 0u) ? GalleryState::Degraded
                  : (meta.count == 0u ? GalleryState::Empty : GalleryState::Ready);
        } else if (wasDeleteOnly) {
            // B24: Stay in DeleteOnly until caller refreshes StorageManager and calls syncStoragePolicy()!
            state = GalleryState::DeleteOnly;
            if (meta.count == 0u) health = GalleryIndexHealth::Empty;
        } else if (meta.count == 0u) {
            state = GalleryState::Empty;
            health = GalleryIndexHealth::Empty;
        } else {
            state = GalleryState::Ready;
        }
        lastFail = GalleryFailReason::None;
        if (outRemovedPhys) *outRemovedPhys = dropPhys;
        return CommitResult::Success;
    }

    bool deletePhoto(IGalleryFS &fs, uint8_t logicalIdx, uint8_t *outRemovedPhys = nullptr) {
        return deletePhotoTx(fs, logicalIdx, outRemovedPhys) == CommitResult::Success;
    }

    // B28: Loads & verifies pixel data for a physical slot — deduplicates damaged photo count per physical slot
    // via corruptSlotMask while separately tracking saturating cumulative & transient read failure counters!
    FileCheckResult loadPhysicalSlotChecked(IGalleryFS &fs, uint8_t physSlot, uint16_t *dst) {
        if (!dst || !canBrowse() || physSlot >= GalleryPhysicalSlots || !meta.slots[physSlot].valid) {
            return FileCheckResult::InvalidFormat;
        }
        const uint16_t slotBit = uint16_t(1u << physSlot);
        char path[32];
        formatGallerySlotPath(physSlot, path);
        size_t sz = 0u;
        const FileCheckResult st = fs.statFile(path, sz);
        if (st != FileCheckResult::Valid) {
            if (totalPhotoReadFailures < 0xFFFFFFFFu) ++totalPhotoReadFailures;
            if (isTransientOrUncertainCheck(st)) {
                uncertainSlotMask |= slotBit;
                if (transientPhotoReadFailures < 0xFFFFFFFFu) ++transientPhotoReadFailures;
            } else {
                corruptSlotMask |= slotBit;
            }
            return st;
        }
        if (sz != GalleryFrameBytes) {
            if (totalPhotoReadFailures < 0xFFFFFFFFu) ++totalPhotoReadFailures;
            corruptSlotMask |= slotBit;
            return FileCheckResult::InvalidSize;
        }
        const FileCheckResult rd = fs.readExactChecked(path, reinterpret_cast<uint8_t *>(dst), GalleryFrameBytes);
        if (rd != FileCheckResult::Valid) {
            if (totalPhotoReadFailures < 0xFFFFFFFFu) ++totalPhotoReadFailures;
            if (isTransientOrUncertainCheck(rd)) {
                uncertainSlotMask |= slotBit;
                if (transientPhotoReadFailures < 0xFFFFFFFFu) ++transientPhotoReadFailures;
            } else {
                corruptSlotMask |= slotBit;
            }
            return rd;
        }
        if ((meta.slots[physSlot].flags & GallerySlotFlagHasCrc) != 0u) {
            const uint32_t actualCrc = galleryCrc32Bytes(dst, GalleryFrameBytes);
            if (actualCrc != meta.slots[physSlot].pixelCrc) {
                if (totalPhotoReadFailures < 0xFFFFFFFFu) ++totalPhotoReadFailures;
                corruptSlotMask |= slotBit;
                return FileCheckResult::ChecksumMismatch;
            }
        }
        // Verified cleanly -> clear any prior corrupt/uncertain flag on this slot!
        corruptSlotMask &= uint16_t(~slotBit);
        uncertainSlotMask &= uint16_t(~slotBit);
        return FileCheckResult::Valid;
    }

    bool loadPhysicalSlotVerified(IGalleryFS &fs, uint8_t physSlot, uint16_t *dst) {
        return loadPhysicalSlotChecked(fs, physSlot, dst) == FileCheckResult::Valid;
    }

    bool loadLogicalPhotoVerified(IGalleryFS &fs, uint8_t logicalIdx, uint16_t *dst) {
        if (logicalIdx >= meta.count) return false;
        return loadPhysicalSlotVerified(fs, meta.order[logicalIdx], dst);
    }

    // Permission queries (enforced internally by savePhotoTx / deletePhotoTx / recoverSingleOrphanPhotoTx)
    bool canBrowse() const {
        return state != GalleryState::Uninitialized;
    }
    bool canSave() const {
        return (state == GalleryState::Empty || state == GalleryState::Ready) && !pendingIndeterminate;
    }
    bool canDelete() const {
        return (state == GalleryState::Ready || state == GalleryState::DeleteOnly) &&
               meta.count > 0u && !pendingIndeterminate;
    }
    // B29 (Section 9.5 Case B): When album is full (12/12) with healthy A/B indices and >= 1 waiting orphan
    // candidate, allow explicit user-selected deletion of 1 formal photo to free space WITHOUT touching candidates!
    bool canFreeSlotForRecovery() const {
        return state == GalleryState::Degraded &&
               meta.count >= GalleryLogicalCap &&
               orphanPhotoCount > 0u &&
               bothMetaValid &&
               !inFallbackMode &&
               !hasIoOrVersionUncertainty &&
               !pendingIndeterminate;
    }

    // Status & metadata accessors
    uint8_t count() const { return meta.count; }
    uint32_t totalShots() const { return meta.totalShots; }
    uint32_t generation() const { return meta.generation; }
    GalleryState galleryState() const { return state; }
    GalleryIndexHealth indexHealth() const { return health; }
    uint8_t corruptPhotoCount() const { return galleryPopcount16(corruptSlotMask); }
    uint8_t uncertainPhotoCount() const { return galleryPopcount16(uncertainSlotMask); }
    uint16_t corruptPhotoMask() const { return corruptSlotMask; }
    uint16_t uncertainPhotoMask() const { return uncertainSlotMask; }
    uint32_t totalReadFailureCount() const { return totalPhotoReadFailures; }
    uint32_t transientReadFailureCount() const { return transientPhotoReadFailures; }
    uint8_t orphanPhotoFileCount() const { return orphanPhotoCount; }
    uint16_t deleteCleanupPendingMask() const { return pendingDeleteCleanupMask; }
    uint8_t indeterminateCount() const { return indeterminateTxCount; }
    bool hasPendingIndeterminate() const { return pendingIndeterminate; }
    bool hasUncertainty() const { return hasIoOrVersionUncertainty; }
    bool hasPendingSaveCandidate() const { return hasPendingSaveTx; }
    const GallerySaveTxRecord &pendingSaveCandidate() const { return pendingSaveTx; }
    bool hasCommittedDelete(uint8_t physSlot) const {
        return (physSlot < GalleryPhysicalSlots) && hasDeleteRecord[physSlot];
    }
    const GalleryDeleteRecord &committedDelete(uint8_t physSlot) const { return deleteRecords[physSlot]; }
    CommitResult lastCommitResult() const { return lastCommit; }
    GalleryFailReason lastFailReason() const { return lastFail; }
    FileCheckResult metaStatusA() const { return lastMetaStatusA; }
    FileCheckResult metaStatusB() const { return lastMetaStatusB; }
    bool isActiveSlotB() const { return activeSlotB; }

    uint8_t physicalSlotAt(uint8_t logicalIdx) const {
        return (logicalIdx < meta.count) ? meta.order[logicalIdx] : GallerySlotNone;
    }

    // Identity tuple for cache consistency (Section 8.4: never confuse recycled physical slots!)
    uint32_t slotShotNum(uint8_t physSlot) const {
        return (physSlot < GalleryPhysicalSlots && meta.slots[physSlot].valid) ? meta.slots[physSlot].shotNum : 0u;
    }
    uint32_t slotPixelCrc(uint8_t physSlot) const {
        return (physSlot < GalleryPhysicalSlots && meta.slots[physSlot].valid) ? meta.slots[physSlot].pixelCrc : 0u;
    }

    PolaroidMeta logicalPolaroidMeta(uint8_t logicalIdx) const {
        PolaroidMeta pm{};
        if (logicalIdx >= meta.count) return pm;
        const uint8_t p = meta.order[logicalIdx];
        if (p >= GalleryPhysicalSlots) return pm;
        const auto &s = meta.slots[p];
        pm.year = s.year;
        pm.month = s.month;
        pm.day = s.day;
        pm.shotNum = static_cast<uint16_t>(s.shotNum > 65535u ? (s.shotNum & 0xFFFFu) : s.shotNum);
        pm.valid = s.valid;
        return pm;
    }

    const GalleryMeta &rawMeta() const { return meta; }

private:
    struct MetaInspect {
        FileCheckResult status = FileCheckResult::NotFound;
        GalleryMeta meta{};
        bool existsOnDisk = false;
    };

    // Inspects one A/B metadata file with 1 bounded retry on transient I/O / short-read (B12.4).
    static MetaInspect inspectMetaFile(IGalleryFS &fs, const char *path) {
        MetaInspect out{};
        for (uint8_t attempt = 0u; attempt < 2u; ++attempt) {
            const FileCheckResult ex = fs.probeExists(path);
            if (ex == FileCheckResult::NotFound) {
                out.status = FileCheckResult::NotFound;
                out.existsOnDisk = false;
                return out;
            }
            if (isTransientOrUncertainCheck(ex)) {
                out.status = ex;
                out.existsOnDisk = true;
                continue;
            }
            out.existsOnDisk = true;
            uint8_t raw[GalleryMetaBytes]{};
            const FileCheckResult rd = fs.readExactChecked(path, raw, GalleryMetaBytes);
            if (rd != FileCheckResult::Valid) {
                out.status = rd;
                if (!isTransientOrUncertainCheck(rd)) return out;
                continue;
            }
            GalleryMeta parsed{};
            out.status = deserializeGalleryMetaChecked(raw, parsed);
            if (out.status == FileCheckResult::Valid) out.meta = parsed;
            return out;
        }
        return out;
    }

    // B21: Strictly safe physical slot selector!
    // Pass 1: Confirmed Empty (NotFound on disk, unreferenced) — prefers slots not referenced by backup first.
    // Pass 2: ConfirmedRetired (explicitly retired/evicted by a healthy committed index) — safe to recycle!
    // NEVER selects RecoverableOrphan, BackupReferenced, PendingTransaction, Corrupt, or Unknown!
    uint8_t pickSafePhysicalSlot(IGalleryFS &fs) const {
        PhysicalSlotState states[GalleryPhysicalSlots]{};
        bool usedBackup[GalleryPhysicalSlots]{};
        if (hasBackupMeta) {
            for (uint8_t i = 0u; i < backupMeta.count; ++i) {
                if (backupMeta.order[i] < GalleryPhysicalSlots) usedBackup[backupMeta.order[i]] = true;
            }
        }
        for (uint8_t p = 0u; p < GalleryPhysicalSlots; ++p) {
            states[p] = classifyPhysicalSlot(fs, p);
        }
        // Pass 1a: Empty and not in backup
        for (uint8_t p = 0u; p < GalleryPhysicalSlots; ++p) {
            if (states[p] == PhysicalSlotState::Empty && !usedBackup[p]) return p;
        }
        // Pass 1b: Empty (e.g. recently evicted & already removed on a 12-photo healthy album)
        for (uint8_t p = 0u; p < GalleryPhysicalSlots; ++p) {
            if (states[p] == PhysicalSlotState::Empty) return p;
        }
        // Pass 2: ConfirmedRetired (healthy evicted/deleted slot whose prior remove() failed — safe to reuse!)
        for (uint8_t p = 0u; p < GalleryPhysicalSlots; ++p) {
            if (states[p] == PhysicalSlotState::ConfirmedRetired) return p;
        }
        // No safe slot exists -> refuse save rather than overwriting RecoverableOrphan/Corrupt/Unknown!
        return GallerySlotNone;
    }

    // B14: Writes candidate metadata to inactive A/B path, re-reads with bounded retries, and distinguishes
    // Success vs Confirmed Failed vs Indeterminate!
    CommitResult commitMetaAB(IGalleryFS &fs, const GalleryMeta &candidate) {
        if (!validateGalleryMetaInvariants(candidate) || fs.isReadOnly()) {
            lastCommit = CommitResult::Failed;
            return CommitResult::Failed;
        }
        uint8_t buf[GalleryMetaBytes]{};
        serializeGalleryMeta(candidate, buf);
        const bool targetB = !activeSlotB;
        const char *targetPath = targetB ? MetaPathB : MetaPathA;
        const char *prevPath   = targetB ? MetaPathA : MetaPathB;

        const bool writeOk = fs.writeAll(targetPath, buf, GalleryMetaBytes);

        // Bounded read-back verification (2 attempts) — catches both transient read glitches AND
        // "write actually succeeded on disk even though writeAll() returned false"!
        FileCheckResult rdRes = FileCheckResult::Unknown;
        uint8_t verifyBuf[GalleryMetaBytes]{};
        GalleryMeta parsed{};
        for (uint8_t attempt = 0u; attempt < 2u; ++attempt) {
            rdRes = fs.readExactChecked(targetPath, verifyBuf, GalleryMetaBytes);
            if (rdRes == FileCheckResult::Valid) {
                if (std::memcmp(buf, verifyBuf, GalleryMetaBytes) == 0 &&
                    deserializeGalleryMetaChecked(verifyBuf, parsed) == FileCheckResult::Valid) {
                    if (meta.generation > 0u) {
                        backupMeta = meta;
                        hasBackupMeta = true;
                        bothMetaValid = true;
                    }
                    meta = candidate;
                    activeSlotB = targetB;
                    lastCommit = CommitResult::Success;
                    return CommitResult::Success;
                }
                break; // Definitively read back different/corrupt bytes
            }
            if (!isTransientOrUncertainCheck(rdRes)) break;
        }

        // Did NOT confirm candidate on targetPath! Decide Confirmed Failed vs Indeterminate:
        if (!writeOk) {
            // Check whether targetPath definitively does NOT contain candidate (NotFound, InvalidSize/truncated,
            // or valid older generation) AND prior index (if any) is still intact.
            const bool targetNotCommitted =
                (rdRes == FileCheckResult::NotFound) ||
                (rdRes == FileCheckResult::InvalidSize) ||
                (rdRes == FileCheckResult::Valid &&
                 (deserializeGalleryMetaChecked(verifyBuf, parsed) != FileCheckResult::Valid ||
                  !generationIsNewer(parsed.generation, meta.generation)));
            if (targetNotCommitted) {
                if (meta.generation == 0u) {
                    lastCommit = CommitResult::Failed;
                    return CommitResult::Failed;
                }
                const MetaInspect prevInsp = inspectMetaFile(fs, prevPath);
                if (prevInsp.status == FileCheckResult::Valid && prevInsp.meta.generation == meta.generation) {
                    lastCommit = CommitResult::Failed;
                    return CommitResult::Failed;
                }
            }
            // Cannot prove targetPath wasn't written or prevPath is intact -> Indeterminate!
            lastCommit = CommitResult::Indeterminate;
            return CommitResult::Indeterminate;
        }

        // writeOk == true, yet readback did NOT confirm candidate!
        if (isTransientOrUncertainCheck(rdRes)) {
            // Write succeeded, readback suffered persistent I/O error -> disk likely has new meta!
            lastCommit = CommitResult::Indeterminate;
            return CommitResult::Indeterminate;
        }
        // writeOk == true, readback succeeded cleanly with mismatched/corrupt bytes -> check prevPath!
        if (meta.generation == 0u) {
            if (rdRes == FileCheckResult::NotFound || rdRes == FileCheckResult::InvalidSize ||
                deserializeGalleryMetaChecked(verifyBuf, parsed) != FileCheckResult::Valid) {
                lastCommit = CommitResult::Failed;
                return CommitResult::Failed;
            }
        } else {
            const MetaInspect prevInsp = inspectMetaFile(fs, prevPath);
            if (prevInsp.status == FileCheckResult::Valid && prevInsp.meta.generation == meta.generation &&
                (rdRes == FileCheckResult::NotFound || rdRes == FileCheckResult::InvalidSize ||
                 deserializeGalleryMetaChecked(verifyBuf, parsed) != FileCheckResult::Valid ||
                 !generationIsNewer(parsed.generation, meta.generation))) {
                lastCommit = CommitResult::Failed;
                return CommitResult::Failed;
            }
        }
        lastCommit = CommitResult::Indeterminate;
        return CommitResult::Indeterminate;
    }

    static bool isSlotInMeta(const GalleryMeta &m, uint8_t physSlot) {
        for (uint8_t i = 0u; i < m.count; ++i) {
            if (m.order[i] == physSlot) return true;
        }
        return false;
    }

    static bool doesDeleteRecordMatchSlot(const GalleryDeleteRecord &del, const GalleryMeta &m, uint8_t p) {
        if (p >= GalleryPhysicalSlots || del.physicalSlot != p || !m.slots[p].valid) return false;
        // Generation bound: NEVER match a newer photo written AFTER del.targetGalleryGen!
        if (generationIsNewer(m.generation, del.targetGalleryGen)) return false;
        // Identity check: shotNumber AND pixelCrc (if recorded) must match!
        if (del.shotNumber != 0u) {
            if (m.slots[p].shotNum != del.shotNumber) return false;
        } else {
            if (m.slots[p].shotNum != 0u) return false;
        }
        if ((del.flags & GalleryDeleteFlagHasCrc) != 0u &&
            (m.slots[p].flags & GallerySlotFlagHasCrc) != 0u) {
            if (m.slots[p].pixelCrc != del.pixelCrc) return false;
        }
        return true;
    }

    uint8_t applyCommittedDeletesToMeta(GalleryMeta &m) const {
        uint8_t filtered = 0u;
        uint8_t outCount = 0u;
        uint8_t newOrder[GalleryLogicalCap]{};
        for (uint8_t i = 0u; i < GalleryLogicalCap; ++i) newOrder[i] = GallerySlotNone;
        for (uint8_t i = 0u; i < m.count; ++i) {
            const uint8_t p = m.order[i];
            if (p < GalleryPhysicalSlots && hasDeleteRecord[p] &&
                doesDeleteRecordMatchSlot(deleteRecords[p], m, p)) {
                const uint32_t dCrc = deleteRecords[p].pixelCrc;
                const uint8_t dHasCrc = ((deleteRecords[p].flags & GalleryDeleteFlagHasCrc) != 0u)
                                      ? GallerySlotFlagHasCrc : 0u;
                m.slots[p] = GallerySlotMeta{};
                m.slots[p].flags = uint8_t(GallerySlotFlagRetired | dHasCrc);
                m.slots[p].pixelCrc = dCrc;
                ++filtered;
                continue;
            }
            newOrder[outCount++] = p;
        }
        if (filtered > 0u) {
            m.count = outCount;
            for (uint8_t i = 0u; i < GalleryLogicalCap; ++i) m.order[i] = newOrder[i];
        }
        return filtered;
    }

    static FileCheckResult inspectSaveTxFile(IGalleryFS &fs, GallerySaveTxRecord &out) {
        for (uint8_t attempt = 0u; attempt < 2u; ++attempt) {
            const FileCheckResult ex = fs.probeExists(GallerySaveTxPath);
            if (ex == FileCheckResult::NotFound) return FileCheckResult::NotFound;
            if (isTransientOrUncertainCheck(ex)) {
                if (attempt == 1u) return ex;
                continue;
            }
            uint8_t raw[GallerySaveTxBytes]{};
            const FileCheckResult rd = fs.readExactChecked(GallerySaveTxPath, raw, sizeof(raw));
            if (rd != FileCheckResult::Valid) {
                if (!isTransientOrUncertainCheck(rd) || attempt == 1u) return rd;
                continue;
            }
            return deserializeGallerySaveTxChecked(raw, out, GalleryPhysicalSlots);
        }
        return FileCheckResult::IoError;
    }

    static FileCheckResult inspectDeleteRecordFile(IGalleryFS &fs, uint8_t physSlot, GalleryDeleteRecord &out) {
        char delPath[32];
        formatGalleryDeletePath(physSlot, delPath);
        for (uint8_t attempt = 0u; attempt < 2u; ++attempt) {
            const FileCheckResult ex = fs.probeExists(delPath);
            if (ex == FileCheckResult::NotFound) return FileCheckResult::NotFound;
            if (isTransientOrUncertainCheck(ex)) {
                if (attempt == 1u) return ex;
                continue;
            }
            uint8_t raw[GalleryDeleteBytes]{};
            const FileCheckResult rd = fs.readExactChecked(delPath, raw, sizeof(raw));
            if (rd != FileCheckResult::Valid) {
                if (!isTransientOrUncertainCheck(rd) || attempt == 1u) return rd;
                continue;
            }
            return deserializeGalleryDeleteRecordChecked(raw, out, physSlot, GalleryPhysicalSlots);
        }
        return FileCheckResult::IoError;
    }

    static CommitResult writeAndVerifySaveTx(IGalleryFS &fs, const GallerySaveTxRecord &rec) {
        uint8_t raw[GallerySaveTxBytes]{};
        serializeGallerySaveTx(rec, raw);
        const bool writeOk = fs.writeAll(GallerySaveTxPath, raw, sizeof(raw));
        uint8_t verifyBuf[GallerySaveTxBytes]{};
        FileCheckResult rd = FileCheckResult::Unknown;
        for (uint8_t attempt = 0u; attempt < 2u; ++attempt) {
            rd = fs.readExactChecked(GallerySaveTxPath, verifyBuf, sizeof(verifyBuf));
            if (rd == FileCheckResult::Valid) {
                GallerySaveTxRecord parsed{};
                if (std::memcmp(raw, verifyBuf, sizeof(raw)) == 0 &&
                    deserializeGallerySaveTxChecked(verifyBuf, parsed, GalleryPhysicalSlots) == FileCheckResult::Valid) {
                    return CommitResult::Success;
                }
                return CommitResult::Failed;
            }
            if (!isTransientOrUncertainCheck(rd)) return CommitResult::Failed;
        }
        return writeOk ? CommitResult::Indeterminate : CommitResult::Failed;
    }

    static CommitResult writeAndVerifyDeleteRecord(IGalleryFS &fs, const GalleryDeleteRecord &rec) {
        char delPath[32];
        formatGalleryDeletePath(rec.physicalSlot, delPath);
        uint8_t raw[GalleryDeleteBytes]{};
        serializeGalleryDeleteRecord(rec, raw);
        const bool writeOk = fs.writeAll(delPath, raw, sizeof(raw));
        uint8_t verifyBuf[GalleryDeleteBytes]{};
        FileCheckResult rd = FileCheckResult::Unknown;
        for (uint8_t attempt = 0u; attempt < 2u; ++attempt) {
            rd = fs.readExactChecked(delPath, verifyBuf, sizeof(verifyBuf));
            if (rd == FileCheckResult::Valid) {
                GalleryDeleteRecord parsed{};
                if (std::memcmp(raw, verifyBuf, sizeof(raw)) == 0 &&
                    deserializeGalleryDeleteRecordChecked(verifyBuf, parsed, rec.physicalSlot, GalleryPhysicalSlots) == FileCheckResult::Valid) {
                    return CommitResult::Success;
                }
                return CommitResult::Failed;
            }
            if (!isTransientOrUncertainCheck(rd)) return CommitResult::Failed;
        }
        return writeOk ? CommitResult::Indeterminate : CommitResult::Failed;
    }

    // Validates referenced photo files WITHOUT deleting anything; separates transient stat I/O from real missing/bad-size!
    static GalleryMeta inspectReferencedSlots(IGalleryFS &fs, const GalleryMeta &in,
                                              uint16_t &outBadMask, uint16_t &outUncertainMask, bool &outHadIoError) {
        GalleryMeta clean{};
        clean.magic = GalleryMetaMagic;
        clean.version = GalleryMetaVersion;
        clean.generation = in.generation;
        clean.totalShots = in.totalShots;
        outBadMask = 0u;
        outUncertainMask = 0u;
        outHadIoError = false;
        // B21: Preserve ConfirmedRetired tombstones & CRC fingerprints across reboots/reloads!
        for (uint8_t p = 0u; p < GalleryPhysicalSlots; ++p) {
            if (!in.slots[p].valid && (in.slots[p].flags & GallerySlotFlagRetired) != 0u) {
                clean.slots[p] = in.slots[p];
            }
        }
        for (uint8_t i = 0; i < in.count; ++i) {
            const uint8_t p = in.order[i];
            if (p >= GalleryPhysicalSlots || !in.slots[p].valid) {
                if (p < GalleryPhysicalSlots) outBadMask |= uint16_t(1u << p);
                continue;
            }
            char path[32];
            formatGallerySlotPath(p, path);
            size_t sz = 0u;
            const FileCheckResult st = fs.statFile(path, sz);
            if (isTransientOrUncertainCheck(st)) {
                outHadIoError = true;
                outUncertainMask |= uint16_t(1u << p);
                clean.order[clean.count++] = p;
                clean.slots[p] = in.slots[p];
                continue;
            }
            if (st != FileCheckResult::Valid || sz != GalleryFrameBytes) {
                outBadMask |= uint16_t(1u << p);
                continue;
            }
            clean.order[clean.count++] = p;
            clean.slots[p] = in.slots[p];
        }
        return clean;
    }

    // Section 8.3 & B25: Streaming CRC check used during abnormal A/B fallback recovery to prevent a stale backup
    // index from presenting a recycled physical slot's new photo under an old shotNum. Strictly non-destructive!
    static GalleryMeta verifyFallbackSlotCrcs(IGalleryFS &fs, const GalleryMeta &in,
                                              uint16_t &outMismatchMask, uint16_t &outUncertainMask, bool &outHadIoError) {
        GalleryMeta clean{};
        clean.magic = GalleryMetaMagic;
        clean.version = GalleryMetaVersion;
        clean.generation = in.generation;
        clean.totalShots = in.totalShots;
        outMismatchMask = 0u;
        outUncertainMask = 0u;
        outHadIoError = false;
        // B21: Preserve ConfirmedRetired tombstones & CRC fingerprints during fallback CRC verification!
        for (uint8_t p = 0u; p < GalleryPhysicalSlots; ++p) {
            if (!in.slots[p].valid && (in.slots[p].flags & GallerySlotFlagRetired) != 0u) {
                clean.slots[p] = in.slots[p];
            }
        }
        for (uint8_t i = 0; i < in.count; ++i) {
            const uint8_t p = in.order[i];
            if (p >= GalleryPhysicalSlots || !in.slots[p].valid) {
                if (p < GalleryPhysicalSlots) outMismatchMask |= uint16_t(1u << p);
                continue;
            }
            if ((in.slots[p].flags & GallerySlotFlagHasCrc) != 0u) {
                char path[32];
                formatGallerySlotPath(p, path);
                uint32_t diskCrc = 0u;
                const FileCheckResult r = fs.computeFileCrc32Stream(path, GalleryFrameBytes, diskCrc, nullptr);
                if (isTransientOrUncertainCheck(r)) {
                    outHadIoError = true;
                    outUncertainMask |= uint16_t(1u << p);
                    clean.order[clean.count++] = p;
                    clean.slots[p] = in.slots[p];
                    continue;
                }
                if (r != FileCheckResult::Valid || diskCrc != in.slots[p].pixelCrc) {
                    outMismatchMask |= uint16_t(1u << p);
                    continue;
                }
            }
            clean.order[clean.count++] = p;
            clean.slots[p] = in.slots[p];
        }
        return clean;
    }

    static uint8_t countUnreferencedPhotoFiles(IGalleryFS &fs, const GalleryMeta &active,
                                               const GalleryMeta *backup, bool &outHadIoError) {
        bool used[GalleryPhysicalSlots]{};
        for (uint8_t i = 0; i < active.count; ++i) {
            if (active.order[i] < GalleryPhysicalSlots) used[active.order[i]] = true;
        }
        if (backup) {
            for (uint8_t i = 0; i < backup->count; ++i) {
                if (backup->order[i] < GalleryPhysicalSlots) used[backup->order[i]] = true;
            }
        }
        uint8_t cnt = 0u;
        outHadIoError = false;
        for (uint8_t p = 0; p < GalleryPhysicalSlots; ++p) {
            if (used[p]) continue;
            char pth[32];
            formatGallerySlotPath(p, pth);
            size_t sz = 0u;
            const FileCheckResult st = fs.statFile(pth, sz);
            if (isTransientOrUncertainCheck(st)) outHadIoError = true;
            else if (st == FileCheckResult::Valid && sz == GalleryFrameBytes) ++cnt;
        }
        return cnt;
    }

    static void scanAllPhysicalSlotsReadOnly(IGalleryFS &fs, uint8_t &outAnyExisting,
                                             uint8_t &outValidSized, bool &outHadIoError) {
        outAnyExisting = 0u;
        outValidSized = 0u;
        outHadIoError = false;
        for (uint8_t p = 0; p < GalleryPhysicalSlots; ++p) {
            char pth[32];
            formatGallerySlotPath(p, pth);
            size_t sz = 0u;
            const FileCheckResult st = fs.statFile(pth, sz);
            if (isTransientOrUncertainCheck(st)) {
                outHadIoError = true;
            } else if (st == FileCheckResult::Valid) {
                ++outAnyExisting;
                if (sz == GalleryFrameBytes) ++outValidSized;
            }
        }
    }

    static uint8_t countAllExistingPhotoFiles(IGalleryFS &fs, bool &outHadIoError) {
        uint8_t anyEx = 0u, validSz = 0u;
        scanAllPhysicalSlotsReadOnly(fs, anyEx, validSz, outHadIoError);
        return validSz;
    }

    // Non-destructive migration from legacy 6-slot ("POL7") or 12-slot ring ("POL:") /polaroids/meta.bin!
    // In InspectOnly mode (B17): ZERO writes — loads migrated view into memory in ReadOnly state!
    // Never deletes legacy meta.bin and never runs once meta_a.bin/meta_b.bin exist on disk (B12.5)!
    bool tryMigrateLegacy(IGalleryFS &fs, bool allowRepair) {
        constexpr size_t Legacy6Bytes  = 8u + 6u * 8u;  // 56 B
        constexpr size_t Legacy12Bytes = 8u + 12u * 8u; // 104 B
        uint8_t buf[Legacy12Bytes]{};
        size_t n = 0u;
        const FileCheckResult rd = fs.readUpToChecked(LegacyMeta, buf, sizeof(buf), n);
        if (isTransientOrUncertainCheck(rd)) {
            state = GalleryState::RecoveryRequired;
            health = GalleryIndexHealth::Corrupt;
            return false;
        }
        if (rd != FileCheckResult::Valid || (n != Legacy6Bytes && n != Legacy12Bytes)) {
            state = GalleryState::Corrupt;
            health = GalleryIndexHealth::Corrupt;
            return false;
        }

        auto get16 = [](const uint8_t *p) -> uint16_t {
            return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
        };
        auto get32 = [](const uint8_t *p) -> uint32_t {
            return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
        };
        const uint32_t magic = get32(buf + 0);
        const uint8_t cnt = buf[4];
        const uint8_t head = buf[5];
        const uint16_t totalSh = get16(buf + 6);

        int cap = 0;
        if (n == Legacy6Bytes && magic == LegacyMagic6 && cnt <= 6u && head < 6u) cap = 6;
        else if (n == Legacy12Bytes && magic == LegacyMagic12 && cnt <= 12u && head < 12u) cap = 12;
        else {
            state = GalleryState::Corrupt;
            health = GalleryIndexHealth::Corrupt;
            return false;
        }

        GalleryMeta mig{};
        mig.generation = 1u;
        mig.totalShots = totalSh;
        uint16_t badMask = 0u;
        bool slotIo = false;
        for (int k = 0; k < int(cnt); ++k) {
            const int newestSlot = (int(head) + cap - 1 - k) % cap;
            const uint8_t *sp = buf + 8u + size_t(newestSlot) * 8u;
            const uint16_t yy = get16(sp + 0);
            const uint8_t mo = sp[2];
            const uint8_t dd = sp[3];
            const uint16_t sh = get16(sp + 4);
            const uint8_t val = sp[6];
            if (!val) { badMask |= uint16_t(1u << newestSlot); continue; }
            char path[32];
            formatGallerySlotPath(uint8_t(newestSlot), path);
            size_t sz = 0u;
            const FileCheckResult st = fs.statFile(path, sz);
            if (isTransientOrUncertainCheck(st)) {
                slotIo = true;
                uncertainSlotMask |= uint16_t(1u << newestSlot);
            } else if (st != FileCheckResult::Valid || sz != GalleryFrameBytes) {
                badMask |= uint16_t(1u << newestSlot);
                continue;
            }
            const uint8_t p = uint8_t(newestSlot);
            mig.order[mig.count++] = p;
            mig.slots[p].year = yy;
            mig.slots[p].month = mo;
            mig.slots[p].day = dd;
            mig.slots[p].valid = 1u;
            mig.slots[p].flags = 0u; // Legacy photo: no pixel CRC recorded yet
            mig.slots[p].shotNum = sh;
            mig.slots[p].pixelCrc = 0u;
        }
        if (mig.count == 0u && cnt > 0u) {
            state = slotIo ? GalleryState::RecoveryRequired : GalleryState::Corrupt;
            health = GalleryIndexHealth::Corrupt;
            return false;
        }

        corruptSlotMask = badMask;
        health = (badMask != 0u) ? GalleryIndexHealth::PrunedPartial : GalleryIndexHealth::MigratedFromLegacy;

        if (!allowRepair || slotIo) {
            // B17: Read-only / degraded inspection of legacy album — ZERO writes!
            meta = mig;
            activeSlotB = false;
            state = slotIo ? GalleryState::Degraded : GalleryState::ReadOnly;
            return true;
        }

        // Persist new meta_a.bin non-destructively (keep legacy meta.bin intact if commit fails!).
        activeSlotB = true; // Next commit writes MetaPathA!
        const CommitResult cr = commitMetaAB(fs, mig);
        if (cr == CommitResult::Success) {
            state = (meta.count == 0u) ? GalleryState::Empty : GalleryState::Ready;
        } else if (cr == CommitResult::Indeterminate) {
            meta = mig;
            pendingIndeterminate = true;
            ++indeterminateTxCount;
            state = GalleryState::RecoveryRequired;
        } else {
            // Migration write failed -> allow read-only browsing of migrated index, block writes!
            meta = mig;
            activeSlotB = false;
            state = GalleryState::ReadOnly;
        }
        return true;
    }

    GalleryMeta meta{};
    GalleryMeta backupMeta{};
    bool hasBackupMeta = false;
    bool bothMetaValid = false;
    bool inFallbackMode = false;
    bool missingPeerMeta = false;
    bool hasIoOrVersionUncertainty = false;
    bool activeSlotB = false;
    GalleryState state = GalleryState::Uninitialized;
    GalleryIndexHealth health = GalleryIndexHealth::Empty;
    uint16_t corruptSlotMask = 0u;
    uint16_t uncertainSlotMask = 0u;
    uint32_t totalPhotoReadFailures = 0u;
    uint32_t transientPhotoReadFailures = 0u;
    uint8_t orphanPhotoCount = 0u;
    uint16_t pendingDeleteCleanupMask = 0u;
    uint8_t indeterminateTxCount = 0u;
    bool pendingIndeterminate = false;
    bool hasPendingSaveTx = false;
    GallerySaveTxRecord pendingSaveTx{};
    bool hasDeleteRecord[GalleryPhysicalSlots]{};
    GalleryDeleteRecord deleteRecords[GalleryPhysicalSlots]{};
    CommitResult lastCommit = CommitResult::Success;
    GalleryFailReason lastFail = GalleryFailReason::None;
    FileCheckResult lastMetaStatusA = FileCheckResult::NotFound;
    FileCheckResult lastMetaStatusB = FileCheckResult::NotFound;
};

#ifdef ARDUINO
class FfatGalleryFS : public IGalleryFS {
public:
    void bindStorageGuard(const StorageManager *sm) { storageGuard = sm; }

    bool isReadOnly() const override {
        if (!storageGuard) return false;
        const auto st = storageGuard->currentState();
        return !storageGuard->isMounted() || st == StorageState::ReadOnly ||
               st == StorageState::RecoveryRequired || st == StorageState::MountFailed ||
               st == StorageState::Uninitialized;
    }
    // B22: Direct POSIX ::stat("/ffat" + path) with errno classification — NEVER conflates ENOENT with
    // unmounted VFS, open-file exhaustion (EMFILE), OOM (ENOMEM), or I/O errors (EIO)!
    FileCheckResult probeExists(const char *path) override {
        return probeFfatFile(storageGuard, path, false).status;
    }
    FileCheckResult statFile(const char *path, size_t &outSize) override {
        outSize = 0u;
        const FileProbeResult pr = probeFfatFile(storageGuard, path, false);
        if (pr.status == FileCheckResult::Valid) outSize = pr.size;
        return pr.status;
    }
    bool exists(const char *path) override {
        return probeExists(path) == FileCheckResult::Valid;
    }
    bool fileSize(const char *path, size_t &outSize) override {
        return statFile(path, outSize) == FileCheckResult::Valid;
    }
    size_t freeBytes() const override {
        if (storageGuard && !storageGuard->isMounted()) return 0u;
        return FFat.freeBytes();
    }
    bool writeAll(const char *path, const uint8_t *data, size_t len) override {
        if (isReadOnly() || !path || !data || len == 0u) return false;
        File f = FFat.open(path, FILE_WRITE);
        if (!f && std::strncmp(path, "/polaroids/", 11u) == 0) {
            FFat.mkdir("/polaroids");
            f = FFat.open(path, FILE_WRITE);
        }
        if (!f) return false;
        constexpr size_t Chunk = 16384u;
        size_t written = 0u;
        while (written < len) {
            const size_t want = (len - written > Chunk) ? Chunk : (len - written);
            const size_t w = f.write(data + written, want);
            if (w != want) {
                f.close();
                return false;
            }
            written += w;
            if (len > Chunk) delay(1);
        }
        f.flush();
        f.close();
        return written == len;
    }
    FileCheckResult readExactChecked(const char *path, uint8_t *dst, size_t len) override {
        if (!path || !dst || len == 0u) return FileCheckResult::InvalidFormat;
        const FileProbeResult pr = probeFfatFile(storageGuard, path, false);
        if (pr.status != FileCheckResult::Valid) return pr.status;
        if (pr.size != len) return FileCheckResult::InvalidSize;
        errno = 0;
        File f = FFat.open(path, FILE_READ);
        if (!f) {
            const int err = errno;
            return classifyPosixOpenError(storageGuard ? storageGuard->isMounted() : true, err);
        }
        constexpr size_t Chunk = 16384u;
        size_t got = 0u;
        while (got < len) {
            const size_t want = (len - got > Chunk) ? Chunk : (len - got);
            const size_t r = f.read(dst + got, want);
            if (r == 0u) break;
            got += r;
            if (len > Chunk) delay(1);
        }
        f.close();
        return (got == len) ? FileCheckResult::Valid : FileCheckResult::ShortRead;
    }
    bool readExact(const char *path, uint8_t *dst, size_t len) override {
        return readExactChecked(path, dst, len) == FileCheckResult::Valid;
    }
    FileCheckResult readUpToChecked(const char *path, uint8_t *dst, size_t maxLen, size_t &outRead) override {
        outRead = 0u;
        if (!path || !dst || maxLen == 0u) return FileCheckResult::InvalidFormat;
        const FileProbeResult pr = probeFfatFile(storageGuard, path, false);
        if (pr.status != FileCheckResult::Valid) return pr.status;
        errno = 0;
        File f = FFat.open(path, FILE_READ);
        if (!f) {
            const int err = errno;
            return classifyPosixOpenError(storageGuard ? storageGuard->isMounted() : true, err);
        }
        outRead = f.read(dst, maxLen);
        f.close();
        if (outRead == 0u && pr.size > 0u) return FileCheckResult::ShortRead;
        return FileCheckResult::Valid;
    }
    size_t readUpTo(const char *path, uint8_t *dst, size_t maxLen) override {
        size_t n = 0u;
        return readUpToChecked(path, dst, maxLen, n) == FileCheckResult::Valid ? n : 0u;
    }
    // B15 + B22: Streaming 8 KB chunk CRC32 read-back verification with POSIX stat error classification!
    FileCheckResult computeFileCrc32Stream(const char *path, size_t expectedSize, uint32_t &outCrc,
                                           void (*yieldCb)() = nullptr) override {
        outCrc = 0u;
        if (!path) return FileCheckResult::InvalidFormat;
        const FileProbeResult pr = probeFfatFile(storageGuard, path, false);
        if (pr.status != FileCheckResult::Valid) return pr.status;
        if (pr.size != expectedSize) return FileCheckResult::InvalidSize;
        errno = 0;
        File f = FFat.open(path, FILE_READ);
        if (!f) {
            const int err = errno;
            return classifyPosixOpenError(storageGuard ? storageGuard->isMounted() : true, err);
        }
        constexpr size_t HeapChunk = 8192u;
        uint8_t *heapBuf = static_cast<uint8_t *>(heap_caps_malloc(HeapChunk, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!heapBuf) heapBuf = static_cast<uint8_t *>(std::malloc(HeapChunk));
        uint8_t stackFallback[256];
        uint8_t *buf = heapBuf ? heapBuf : stackFallback;
        const size_t chunkCap = heapBuf ? HeapChunk : sizeof(stackFallback);

        uint32_t crc = 0u;
        size_t total = 0u;
        size_t sinceYield = 0u;
        while (total < expectedSize) {
            const size_t want = (expectedSize - total > chunkCap) ? chunkCap : (expectedSize - total);
            const size_t r = f.read(buf, want);
            if (r == 0u) break;
            crc = galleryCrc32Update(crc, buf, r);
            total += r;
            sinceYield += r;
            if (sinceYield >= 32768u) {
                sinceYield = 0u;
                if (yieldCb) yieldCb();
                else delay(1);
            }
        }
        f.close();
        if (heapBuf) heap_caps_free(heapBuf);
        if (total != expectedSize) return FileCheckResult::ShortRead;
        outCrc = crc;
        return FileCheckResult::Valid;
    }
    bool remove(const char *path) override {
        if (isReadOnly()) return false;
        return path && FFat.remove(path);
    }

private:
    const StorageManager *storageGuard = nullptr;
};
#endif

} // namespace aquarium
