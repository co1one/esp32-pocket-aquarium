#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <algorithm>
#include "audio_store.h"
#include "storage_manager.h"
#include "ffat_file_probe.h"
#ifdef ARDUINO
#include <cerrno>
#endif

namespace aquarium {

// v43.9.1 Transactional, crash-recoverable custom audio upload & unique-backup-safe boot recovery
// (B02, B11, B16, B17). Pure C++ host-testable engine with fault-injectable IAudioFS backend;
// zero full-file SRAM buffering!

enum class AudioSlotId : uint8_t {
    Bgm1 = 0,
    Bgm2 = 1,
    Bgm3 = 2,
    Alarm = 3,
    Greet = 4,
    Count = 5,
    Invalid = 255
};

enum class AudioUploadError : uint8_t {
    Ok = 0,
    StorageNotReady,
    BakerBusy,
    InvalidSlot,
    LowSpace,
    FormatUnsupported,
    FileCorrupt,
    FileTooShort,
    FileTooLarge,
    CreateFailed,
    WriteFailed,
    CommitFailed,
    CommitIndeterminate,
    RecoveryPending,
    Aborted
};

inline const char *audioUploadErrorCode(AudioUploadError err) {
    switch (err) {
        case AudioUploadError::Ok:                  return "OK";
        case AudioUploadError::StorageNotReady:     return "STORAGE_ERR";
        case AudioUploadError::BakerBusy:           return "BAKER_BUSY";
        case AudioUploadError::InvalidSlot:         return "BAD_SLOT";
        case AudioUploadError::LowSpace:            return "LOW_SPACE";
        case AudioUploadError::FormatUnsupported:   return "BAD_FORMAT";
        case AudioUploadError::FileCorrupt:         return "CORRUPT";
        case AudioUploadError::FileTooShort:        return "TOO_SHORT";
        case AudioUploadError::FileTooLarge:        return "TOO_LARGE";
        case AudioUploadError::CreateFailed:        return "CREATE_ERR";
        case AudioUploadError::WriteFailed:         return "WRITE_ERR";
        case AudioUploadError::CommitFailed:        return "COMMIT_ERR";
        case AudioUploadError::CommitIndeterminate: return "COMMIT_UNCERTAIN";
        case AudioUploadError::RecoveryPending:     return "RECOVERY_PENDING";
        case AudioUploadError::Aborted:             return "ABORTED";
        default:                                    return "ERR";
    }
}

inline const char *audioUploadErrorZh(AudioUploadError err) {
    switch (err) {
        case AudioUploadError::Ok:                  return "保存成功";
        case AudioUploadError::StorageNotReady:     return "设备存储异常";
        case AudioUploadError::BakerBusy:           return "设备正在准备音频";
        case AudioUploadError::InvalidSlot:         return "未知音频槽位";
        case AudioUploadError::LowSpace:            return "存储空间不足";
        case AudioUploadError::FormatUnsupported:   return "音频格式不支持";
        case AudioUploadError::FileCorrupt:         return "音频文件损坏";
        case AudioUploadError::FileTooShort:        return "音频文件损坏";
        case AudioUploadError::FileTooLarge:        return "音频文件超出上限";
        case AudioUploadError::CreateFailed:        return "保存失败，已保留原音乐";
        case AudioUploadError::WriteFailed:         return "保存失败，已保留原音乐";
        case AudioUploadError::CommitFailed:        return "保存失败，已保留原音乐";
        case AudioUploadError::CommitIndeterminate: return "保存结果待确认，请稍后重新检查存储";
        case AudioUploadError::RecoveryPending:     return "该槽位存在待恢复备份，请先重试恢复";
        case AudioUploadError::Aborted:             return "上传已取消";
        default:                                    return "保存失败，已保留原音乐";
    }
}

inline AudioSlotId parseAudioSlotName(const char *slotName) {
    if (!slotName || !slotName[0]) return AudioSlotId::Invalid;
    if (std::strcmp(slotName, "bgm") == 0 || std::strcmp(slotName, "bgm1") == 0) return AudioSlotId::Bgm1;
    if (std::strcmp(slotName, "bgm2") == 0) return AudioSlotId::Bgm2;
    if (std::strcmp(slotName, "bgm3") == 0) return AudioSlotId::Bgm3;
    if (std::strcmp(slotName, "alarm") == 0) return AudioSlotId::Alarm;
    if (std::strcmp(slotName, "greet") == 0) return AudioSlotId::Greet;
    return AudioSlotId::Invalid;
}

inline const char *audioSlotOfficialPath(AudioSlotId slot) {
    switch (slot) {
        case AudioSlotId::Bgm1:  return "/audio/custom_bgm.adp";
        case AudioSlotId::Bgm2:  return "/audio/custom_bgm2.adp";
        case AudioSlotId::Bgm3:  return "/audio/custom_bgm3.adp";
        case AudioSlotId::Alarm: return "/audio/custom_alarm.adp";
        case AudioSlotId::Greet: return "/audio/custom_greet.adp";
        default:                 return nullptr;
    }
}

inline const char *audioSlotTmpPath(AudioSlotId slot) {
    switch (slot) {
        case AudioSlotId::Bgm1:  return "/audio/custom_bgm.tmp";
        case AudioSlotId::Bgm2:  return "/audio/custom_bgm2.tmp";
        case AudioSlotId::Bgm3:  return "/audio/custom_bgm3.tmp";
        case AudioSlotId::Alarm: return "/audio/custom_alarm.tmp";
        case AudioSlotId::Greet: return "/audio/custom_greet.tmp";
        default:                 return nullptr;
    }
}

inline const char *audioSlotBakPath(AudioSlotId slot) {
    switch (slot) {
        case AudioSlotId::Bgm1:  return "/audio/custom_bgm.bak";
        case AudioSlotId::Bgm2:  return "/audio/custom_bgm2.bak";
        case AudioSlotId::Bgm3:  return "/audio/custom_bgm3.bak";
        case AudioSlotId::Alarm: return "/audio/custom_alarm.bak";
        case AudioSlotId::Greet: return "/audio/custom_greet.bak";
        default:                 return nullptr;
    }
}

// B23: Durable deletion tombstone path per custom audio slot!
inline const char *audioSlotDelPath(AudioSlotId slot) {
    switch (slot) {
        case AudioSlotId::Bgm1:  return "/audio/custom_bgm.del";
        case AudioSlotId::Bgm2:  return "/audio/custom_bgm2.del";
        case AudioSlotId::Bgm3:  return "/audio/custom_bgm3.del";
        case AudioSlotId::Alarm: return "/audio/custom_alarm.del";
        case AudioSlotId::Greet: return "/audio/custom_greet.del";
        default:                 return nullptr;
    }
}

constexpr uint32_t AudioDeleteMagic       = 0x4144454Cu; // "ADEL"
constexpr uint16_t AudioDeleteVersion     = 1u;
constexpr size_t   AudioDeleteRecordBytes = 24u;

enum class AudioDeleteState : uint8_t {
    Committed = 1u
};

struct AudioDeleteRecord {
    uint32_t magic      = AudioDeleteMagic;
    uint16_t version    = AudioDeleteVersion;
    uint8_t  slot       = 0xFFu;
    uint8_t  state      = static_cast<uint8_t>(AudioDeleteState::Committed);
    uint32_t generation = 1u;
    uint32_t deletedCrc = 0u;
    uint32_t reserved   = 0u;
    uint32_t crc        = 0u;
};

inline size_t audioSlotMaxBytes(AudioSlotId slot) {
    constexpr size_t TrackMax = 524288u; // ~47.5s IMA-ADPCM @ 22050 Hz
    constexpr size_t SfxMax   = 65536u;  // ~5.9s IMA-ADPCM @ 22050 Hz
    return (slot == AudioSlotId::Greet) ? SfxMax : TrackMax;
}

// Compact IEEE 802.3 CRC32 helper (64 B LUT, zero heap) for upload read-back content integrity verification.
inline uint32_t audioCrc32Update(uint32_t crc, const uint8_t *data, size_t len) {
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

// Strict little-endian AdpHeader validation with 64-bit integer-overflow guards!
inline AudioUploadError validateAdpHeaderBytes(const uint8_t hdrBytes[sizeof(AdpHeader)],
                                               size_t maxFileBytes,
                                               size_t *expectedFileBytesOut = nullptr) {
    auto get32 = [](const uint8_t *p) -> uint32_t {
        return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
    };
    auto get16 = [](const uint8_t *p) -> uint16_t {
        return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
    };
    const uint32_t magic        = get32(hdrBytes + 0);
    const uint32_t sampleRate   = get32(hdrBytes + 4);
    const uint32_t totalSamples = get32(hdrBytes + 8);
    const uint16_t flags        = get16(hdrBytes + 12);
    const uint16_t reserved     = get16(hdrBytes + 14);

    if (magic != AdpMagic) return AudioUploadError::FormatUnsupported;
    if (sampleRate != AdpSampleRate) return AudioUploadError::FormatUnsupported;
    if (reserved != 0u) return AudioUploadError::FormatUnsupported;
    if ((flags & ~uint16_t(AdpFlagLoop | AdpFlagCustom)) != 0u) return AudioUploadError::FormatUnsupported;
    if (totalSamples < 128u) return AudioUploadError::FileTooShort;

    const uint64_t dataBytes64 = (uint64_t(totalSamples) + 1ULL) / 2ULL;
    const uint64_t totalBytes64 = uint64_t(sizeof(AdpHeader)) + dataBytes64;
    if (totalBytes64 > uint64_t(maxFileBytes)) return AudioUploadError::FileTooLarge;
    if (expectedFileBytesOut) *expectedFileBytesOut = static_cast<size_t>(totalBytes64);
    return AudioUploadError::Ok;
}

// Abstract filesystem interface for transactional audio upload & recovery (supports fault injection & read-only enforcement).
class IAudioFS {
public:
    virtual ~IAudioFS() = default;
    virtual bool exists(const char *path) = 0;
    virtual bool fileSize(const char *path, size_t &outSize) = 0;
    virtual size_t freeBytes() const = 0;
    virtual bool openWrite(const char *path) = 0;
    virtual size_t write(const uint8_t *data, size_t len) = 0;
    virtual bool closeWrite() = 0;
    virtual bool openRead(const char *path) = 0;
    virtual size_t read(uint8_t *dst, size_t len) = 0;
    virtual void closeRead() = 0;
    virtual bool rename(const char *from, const char *to) = 0;
    virtual bool remove(const char *path) = 0;

    // v43.9.2 (B22): Structured inspection & read-only hooks.
    // Default probeExists performs a bounded 2nd exists() check without recursing into fileSize()/statFile().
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
    virtual FileCheckResult openReadChecked(const char *path) {
        const FileCheckResult ex = probeExists(path);
        if (ex != FileCheckResult::Valid) return ex;
        return openRead(path) ? FileCheckResult::Valid : FileCheckResult::IoError;
    }
    virtual FileCheckResult readChecked(uint8_t *dst, size_t len, size_t &outRead) {
        outRead = read(dst, len);
        return FileCheckResult::Valid;
    }
    virtual bool isReadOnly() const { return false; }
};

// Detailed streaming inspection of an ADP1 file on disk (512 B stack buffer, zero heap).
// Strictly separates NotFound, transient IoError/ShortRead, InvalidSize, and InvalidFormat!
inline FileCheckResult inspectAdpFileOnFs(IAudioFS &fs, const char *path, size_t maxFileBytes,
                                          size_t *outSize = nullptr, uint32_t *outCrc = nullptr) {
    if (!path) return FileCheckResult::InvalidFormat;
    size_t diskSize = 0u;
    const FileCheckResult st = fs.statFile(path, diskSize);
    if (st != FileCheckResult::Valid) return st;
    if (outSize) *outSize = diskSize;
    if (diskSize < sizeof(AdpHeader) + 64u || diskSize > maxFileBytes) {
        return FileCheckResult::InvalidSize;
    }
    const FileCheckResult op = fs.openReadChecked(path);
    if (op != FileCheckResult::Valid) return op;

    uint8_t hdrBytes[sizeof(AdpHeader)]{};
    size_t hRead = 0u;
    const FileCheckResult hRes = fs.readChecked(hdrBytes, sizeof(hdrBytes), hRead);
    if (hRes != FileCheckResult::Valid) {
        fs.closeRead();
        return hRes;
    }
    if (hRead != sizeof(hdrBytes)) {
        fs.closeRead();
        return FileCheckResult::ShortRead;
    }
    size_t expectedBytes = 0u;
    const AudioUploadError hdrErr = validateAdpHeaderBytes(hdrBytes, maxFileBytes, &expectedBytes);
    if (hdrErr != AudioUploadError::Ok) {
        fs.closeRead();
        if (hdrErr == AudioUploadError::FormatUnsupported) return FileCheckResult::InvalidFormat;
        return FileCheckResult::InvalidSize;
    }
    if (diskSize != expectedBytes) {
        fs.closeRead();
        return FileCheckResult::InvalidSize;
    }

    uint32_t crc = audioCrc32Update(0u, hdrBytes, sizeof(hdrBytes));
    uint8_t chunk[512];
    size_t totalRead = hRead;
    while (totalRead < expectedBytes) {
        const size_t want = std::min<size_t>(sizeof(chunk), expectedBytes - totalRead);
        size_t got = 0u;
        const FileCheckResult rRes = fs.readChecked(chunk, want, got);
        if (rRes != FileCheckResult::Valid) {
            fs.closeRead();
            return rRes;
        }
        if (got == 0u) {
            fs.closeRead();
            return FileCheckResult::ShortRead;
        }
        crc = audioCrc32Update(crc, chunk, got);
        totalRead += got;
    }
    fs.closeRead();
    if (totalRead != expectedBytes) return FileCheckResult::ShortRead;
    if (outCrc) *outCrc = crc;
    return FileCheckResult::Valid;
}

// Compatibility wrapper mapping FileCheckResult -> AudioUploadError.
inline AudioUploadError verifyAdpFileOnFs(IAudioFS &fs, const char *path, size_t maxFileBytes) {
    size_t sz = 0u;
    const FileCheckResult r = inspectAdpFileOnFs(fs, path, maxFileBytes, &sz);
    switch (r) {
        case FileCheckResult::Valid:
            return AudioUploadError::Ok;
        case FileCheckResult::InvalidFormat:
        case FileCheckResult::UnsupportedVersion:
            return AudioUploadError::FormatUnsupported;
        case FileCheckResult::InvalidSize:
            if (sz > maxFileBytes) return AudioUploadError::FileTooLarge;
            if (sz < sizeof(AdpHeader) + 64u) return AudioUploadError::FileTooShort;
            return AudioUploadError::FileCorrupt;
        default:
            return AudioUploadError::FileCorrupt;
    }
}

struct AudioSlotInspect {
    FileCheckResult official = FileCheckResult::NotFound;
    FileCheckResult backup   = FileCheckResult::NotFound;
    FileCheckResult temp     = FileCheckResult::NotFound;
};

// B23: Little-endian serialization & strict CRC32 inspection for durable audio delete tombstones (24 B exact).
inline void serializeAudioDeleteRecord(const AudioDeleteRecord &rec, uint8_t out[AudioDeleteRecordBytes]) {
    std::memset(out, 0, AudioDeleteRecordBytes);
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
    put32(out + 0, rec.magic);
    put16(out + 4, rec.version);
    out[6] = rec.slot;
    out[7] = rec.state;
    put32(out + 8, rec.generation);
    put32(out + 12, rec.deletedCrc);
    put32(out + 16, rec.reserved);
    const uint32_t crc = audioCrc32Update(0u, out, AudioDeleteRecordBytes - 4u);
    put32(out + 20, crc);
}

inline FileCheckResult deserializeAudioDeleteRecordChecked(const uint8_t in[AudioDeleteRecordBytes],
                                                           AudioSlotId expectedSlot,
                                                           AudioDeleteRecord &out) {
    auto get16 = [](const uint8_t *p) -> uint16_t {
        return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
    };
    auto get32 = [](const uint8_t *p) -> uint32_t {
        return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
    };
    const uint32_t storedCrc = get32(in + 20);
    const uint32_t calcCrc   = audioCrc32Update(0u, in, AudioDeleteRecordBytes - 4u);
    if (storedCrc != calcCrc) return FileCheckResult::ChecksumMismatch;

    AudioDeleteRecord rec{};
    rec.magic = get32(in + 0);
    rec.version = get16(in + 4);
    rec.slot = in[6];
    rec.state = in[7];
    rec.generation = get32(in + 8);
    rec.deletedCrc = get32(in + 12);
    rec.reserved = get32(in + 16);
    rec.crc = storedCrc;
    if (rec.magic != AudioDeleteMagic) return FileCheckResult::InvalidFormat;
    if (rec.version > AudioDeleteVersion) return FileCheckResult::UnsupportedVersion;
    if (rec.version == 0u || rec.slot != static_cast<uint8_t>(expectedSlot) ||
        rec.state != static_cast<uint8_t>(AudioDeleteState::Committed)) {
        return FileCheckResult::InvalidFormat;
    }
    out = rec;
    return FileCheckResult::Valid;
}

inline FileCheckResult inspectAudioDeleteRecord(IAudioFS &fs, AudioSlotId slot, AudioDeleteRecord *outRec = nullptr) {
    const char *delP = audioSlotDelPath(slot);
    if (!delP) return FileCheckResult::InvalidFormat;
    FileCheckResult lastRes = FileCheckResult::Unknown;
    for (uint8_t attempt = 0u; attempt < 2u; ++attempt) {
        size_t sz = 0u;
        const FileCheckResult st = fs.statFile(delP, sz);
        if (st == FileCheckResult::NotFound) return FileCheckResult::NotFound;
        if (isTransientOrUncertainCheck(st)) {
            lastRes = st;
            continue;
        }
        if (st != FileCheckResult::Valid) return st;
        if (sz != AudioDeleteRecordBytes) return FileCheckResult::InvalidSize;
        const FileCheckResult op = fs.openReadChecked(delP);
        if (op != FileCheckResult::Valid) {
            lastRes = op;
            if (!isTransientOrUncertainCheck(op)) return op;
            continue;
        }
        uint8_t buf[AudioDeleteRecordBytes]{};
        size_t got = 0u;
        const FileCheckResult rd = fs.readChecked(buf, sizeof(buf), got);
        fs.closeRead();
        if (rd != FileCheckResult::Valid) {
            lastRes = rd;
            if (!isTransientOrUncertainCheck(rd)) return rd;
            continue;
        }
        if (got != sizeof(buf)) {
            lastRes = FileCheckResult::ShortRead;
            continue;
        }
        AudioDeleteRecord parsed{};
        const FileCheckResult dec = deserializeAudioDeleteRecordChecked(buf, slot, parsed);
        if (dec == FileCheckResult::Valid && outRec) *outRec = parsed;
        return dec;
    }
    return lastRes;
}

struct AudioRecoveryReport {
    uint8_t validSlots = 0;
    uint8_t playableMask = 0;         // bit 0..4 = confirmed playable official .adp
    uint8_t pendingRecoveryMask = 0;  // bit 0..4 = valid .bak/.tmp pending or transient I/O error
    uint8_t pendingCleanupMask = 0;   // bit 0..4 = committed .del tombstone awaiting cleanup of leftover files (B23)
    uint8_t corruptMask = 0;          // bit 0..4 = corrupt candidate(s) with no valid backup
    uint8_t restoredFromBak = 0;
    uint8_t promotedFromTmp = 0;
    uint8_t cleanedTempFiles = 0;
    uint8_t failedRecoveries = 0;
    bool hadIoError = false;
    bool inspectOnly = false;
};

// Re-inspects an official file with 1 bounded retry if a transient I/O/short-read occurs right after rename.
inline FileCheckResult inspectAdpWithRetry(IAudioFS &fs, const char *path, size_t maxBytes,
                                           uint32_t *outCrc = nullptr, uint8_t maxAttempts = 2u) {
    FileCheckResult res = FileCheckResult::Unknown;
    const uint8_t tries = maxAttempts == 0u ? 1u : maxAttempts;
    for (uint8_t a = 0u; a < tries; ++a) {
        res = inspectAdpFileOnFs(fs, path, maxBytes, nullptr, outCrc);
        if (!isTransientOrUncertainCheck(res)) return res;
    }
    return res;
}

// B11 & B17: Candidate-preserving, idempotent boot/storage recovery across all 5 custom audio slots!
// Core invariants:
// 1. NEVER deletes a valid or unreadable .bak (or .tmp) unless the official .adp is 100% confirmed Valid!
// 2. Transient I/O / ShortRead errors preserve ALL candidates untouched for later recovery.
// 3. In RecoveryMode::InspectOnly (or read-only FS), executes STRICTLY ZERO writes/renames/removes.
// 4. All-corrupt slots report corruption without auto-wiping all candidates.
inline AudioRecoveryReport recoverAllAudioSlots(IAudioFS &fs, RecoveryMode mode = RecoveryMode::RepairAllowed) {
    AudioRecoveryReport rep{};
    const bool allowRepair = (mode == RecoveryMode::RepairAllowed) && !fs.isReadOnly();
    rep.inspectOnly = !allowRepair;

    for (uint8_t i = 0u; i < static_cast<uint8_t>(AudioSlotId::Count); ++i) {
        const auto slot = static_cast<AudioSlotId>(i);
        const uint8_t bit = uint8_t(1u << i);
        const char *offP = audioSlotOfficialPath(slot);
        const char *tmpP = audioSlotTmpPath(slot);
        const char *bakP = audioSlotBakPath(slot);
        const char *delP = audioSlotDelPath(slot);
        const size_t maxB = audioSlotMaxBytes(slot);

        // Phase 0 (B23): Check durable deletion tombstone FIRST!
        // A confirmed committed .del record strictly forbids resurrecting old .bak or .tmp files!
        AudioDeleteRecord delRec{};
        const FileCheckResult delSt = inspectAudioDeleteRecord(fs, slot, &delRec);
        if (delSt == FileCheckResult::Valid) {
            // Committed deletion: keep slot logically deleted (NEVER playable, NEVER promote .bak/.tmp!).
            if (!allowRepair) {
                const bool anyLeft = (fs.probeExists(offP) != FileCheckResult::NotFound) ||
                                     (fs.probeExists(tmpP) != FileCheckResult::NotFound) ||
                                     (fs.probeExists(bakP) != FileCheckResult::NotFound);
                if (anyLeft) rep.pendingCleanupMask |= bit;
                continue;
            }
            auto tryRemoveConfirmGone = [&](const char *p) -> bool {
                const FileCheckResult ex = fs.probeExists(p);
                if (ex == FileCheckResult::NotFound) return true;
                if (isTransientOrUncertainCheck(ex)) {
                    rep.hadIoError = true;
                    return false;
                }
                if (fs.remove(p)) ++rep.cleanedTempFiles;
                const FileCheckResult after = fs.probeExists(p);
                if (isTransientOrUncertainCheck(after)) rep.hadIoError = true;
                return after == FileCheckResult::NotFound;
            };
            const bool offGone = tryRemoveConfirmGone(offP);
            const bool tmpGone = tryRemoveConfirmGone(tmpP);
            const bool bakGone = tryRemoveConfirmGone(bakP);
            if (offGone && tmpGone && bakGone) {
                // All 3 slot files confirmed gone -> now safe to remove .del tombstone!
                if (fs.remove(delP)) ++rep.cleanedTempFiles;
                if (fs.probeExists(delP) != FileCheckResult::NotFound) {
                    rep.pendingCleanupMask |= bit;
                }
            } else {
                // Leftover file could not be removed yet -> KEEP .del tombstone so future reboots NEVER resurrect!
                rep.pendingCleanupMask |= bit;
            }
            continue;
        }
        if (delSt != FileCheckResult::NotFound) {
            // B23 (Section 7.6): Corrupt or unreadable .del record -> DO NOT resurrect old music AND DO NOT wipe candidates!
            rep.pendingRecoveryMask |= bit;
            if (isTransientOrUncertainCheck(delSt)) rep.hadIoError = true;
            else rep.corruptMask |= bit;
            continue;
        }

        // Phase 1: Pure read-only scan of all 3 audio files (Section 4.3: separate reading from repair!)
        const FileCheckResult offSt = inspectAdpWithRetry(fs, offP, maxB, nullptr, 2u);
        const FileCheckResult bakSt = inspectAdpWithRetry(fs, bakP, maxB, nullptr, 2u);
        const FileCheckResult tmpSt = inspectAdpWithRetry(fs, tmpP, maxB, nullptr, 2u);

        // Case 1: Official .adp is 100% confirmed valid!
        if (offSt == FileCheckResult::Valid) {
            ++rep.validSlots;
            rep.playableMask |= bit;
            if (allowRepair) {
                if (tmpSt != FileCheckResult::NotFound && !isTransientOrUncertainCheck(tmpSt)) {
                    if (fs.remove(tmpP)) ++rep.cleanedTempFiles;
                }
                if (bakSt != FileCheckResult::NotFound && !isTransientOrUncertainCheck(bakSt)) {
                    if (fs.remove(bakP)) ++rep.cleanedTempFiles;
                }
            }
            continue;
        }

        // Case 2: Official .adp hit transient/uncertain I/O error -> preserve ALL candidates!
        if (isTransientOrUncertainCheck(offSt)) {
            rep.pendingRecoveryMask |= bit;
            rep.hadIoError = true;
            continue;
        }

        // Case 3: Official is NotFound or definitively corrupt. Check .bak FIRST (protects user's prior audio!).
        if (bakSt == FileCheckResult::Valid) {
            if (!allowRepair) {
                rep.pendingRecoveryMask |= bit;
                continue;
            }
            bool offCleared = (offSt == FileCheckResult::NotFound);
            if (!offCleared) {
                (void)fs.remove(offP);
                offCleared = (fs.probeExists(offP) == FileCheckResult::NotFound);
            }
            if (!offCleared) {
                // Could not clear corrupt official path -> NEVER delete valid .bak!
                ++rep.failedRecoveries;
                rep.pendingRecoveryMask |= bit;
                continue;
            }
            // Attempt rename(.bak -> .adp); regardless of bool return, re-inspect disk state!
            (void)fs.rename(bakP, offP);
            const FileCheckResult offAfter = inspectAdpWithRetry(fs, offP, maxB, nullptr, 2u);
            if (offAfter == FileCheckResult::Valid) {
                ++rep.restoredFromBak;
                ++rep.validSlots;
                rep.playableMask |= bit;
                if (tmpSt != FileCheckResult::NotFound && !isTransientOrUncertainCheck(tmpSt)) {
                    if (fs.remove(tmpP)) ++rep.cleanedTempFiles;
                }
                if (fs.probeExists(bakP) == FileCheckResult::Valid) {
                    if (fs.remove(bakP)) ++rep.cleanedTempFiles;
                }
            } else {
                // Rename failed OR readback failed -> STRICTLY PRESERVE .bak (and valid .tmp)!
                ++rep.failedRecoveries;
                rep.pendingRecoveryMask |= bit;
                if (isTransientOrUncertainCheck(offAfter)) rep.hadIoError = true;
            }
            continue;
        }

        // Case 4: .bak suffered transient/uncertain I/O error -> preserve ALL candidates!
        if (isTransientOrUncertainCheck(bakSt)) {
            rep.pendingRecoveryMask |= bit;
            rep.hadIoError = true;
            continue;
        }

        // Case 5: No valid/uncertain .adp or .bak; .tmp is a complete verified ADP1 file -> safe to promote!
        if (tmpSt == FileCheckResult::Valid) {
            if (!allowRepair) {
                rep.pendingRecoveryMask |= bit;
                continue;
            }
            bool offCleared = (offSt == FileCheckResult::NotFound);
            if (!offCleared) {
                (void)fs.remove(offP);
                offCleared = (fs.probeExists(offP) == FileCheckResult::NotFound);
            }
            if (!offCleared) {
                ++rep.failedRecoveries;
                rep.pendingRecoveryMask |= bit;
                continue;
            }
            (void)fs.rename(tmpP, offP);
            const FileCheckResult offAfter = inspectAdpWithRetry(fs, offP, maxB, nullptr, 2u);
            if (offAfter == FileCheckResult::Valid) {
                ++rep.promotedFromTmp;
                ++rep.validSlots;
                rep.playableMask |= bit;
                if (bakSt != FileCheckResult::NotFound && isDefinitiveCorruptionCheck(bakSt)) {
                    if (fs.remove(bakP)) ++rep.cleanedTempFiles;
                }
                if (fs.probeExists(tmpP) == FileCheckResult::Valid) {
                    if (fs.remove(tmpP)) ++rep.cleanedTempFiles;
                }
            } else {
                // Promotion failed -> NEVER delete valid .tmp!
                ++rep.failedRecoveries;
                rep.pendingRecoveryMask |= bit;
                if (isTransientOrUncertainCheck(offAfter)) rep.hadIoError = true;
            }
            continue;
        }

        // Case 6: .tmp had transient I/O error -> preserve!
        if (isTransientOrUncertainCheck(tmpSt)) {
            rep.pendingRecoveryMask |= bit;
            rep.hadIoError = true;
            continue;
        }

        // Case 7: All existing candidates are definitively corrupt (no valid backup exists).
        // B11 policy: report corruption without auto-wiping all candidates!
        if (isDefinitiveCorruptionCheck(offSt) || isDefinitiveCorruptionCheck(bakSt) ||
            isDefinitiveCorruptionCheck(tmpSt)) {
            rep.corruptMask |= bit;
            rep.pendingRecoveryMask |= bit;
        }
    }
    return rep;
}

// B16 + B23: Durable, crash-consistent custom audio deletion!
// - Persists & read-back-verifies a 24-byte CRC32 AudioDeleteRecord (.del) BEFORE removing .adp/.bak/.tmp
//   so a failed .bak/.tmp cleanup can NEVER resurrect deleted music after reboot!
// - Removes .del ONLY once ALL THREE (.adp, .tmp, .bak) are confirmed NotFound!
// - Extreme 0-byte LowSpace rescue: if .bak AND .tmp are confirmed NotFound and creating .del fails solely
//   due to low space, allows direct deletion of .adp because no backup exists that could resurrect!
inline CommitResult deleteCustomAudioSlot(IAudioFS &fs, AudioSlotId slot, const StorageManager &sm) {
    if (slot == AudioSlotId::Invalid || static_cast<uint8_t>(slot) >= static_cast<uint8_t>(AudioSlotId::Count)) {
        return CommitResult::Failed;
    }
    if (!sm.canDelete() || fs.isReadOnly()) {
        return CommitResult::Failed;
    }
    const char *offP = audioSlotOfficialPath(slot);
    const char *tmpP = audioSlotTmpPath(slot);
    const char *bakP = audioSlotBakPath(slot);
    const char *delP = audioSlotDelPath(slot);

    // Phase 1: Probe all 4 paths before any destructive operation!
    const FileCheckResult offEx = fs.probeExists(offP);
    const FileCheckResult tmpEx = fs.probeExists(tmpP);
    const FileCheckResult bakEx = fs.probeExists(bakP);
    AudioDeleteRecord existingDel{};
    const FileCheckResult delSt = inspectAudioDeleteRecord(fs, slot, &existingDel);

    if (isTransientOrUncertainCheck(offEx) || isTransientOrUncertainCheck(tmpEx) ||
        isTransientOrUncertainCheck(bakEx) || isTransientOrUncertainCheck(delSt)) {
        return CommitResult::Indeterminate;
    }
    if (isDefinitiveCorruptionCheck(delSt)) {
        // Existing corrupt delete tombstone -> do not wipe blindly; require recovery inspection!
        return CommitResult::Indeterminate;
    }

    // Already completely clean & absent -> idempotent Success!
    if (offEx == FileCheckResult::NotFound && tmpEx == FileCheckResult::NotFound &&
        bakEx == FileCheckResult::NotFound && delSt == FileCheckResult::NotFound) {
        return CommitResult::Success;
    }

    // Phase 2: Commit durable 24-byte deletion tombstone FIRST (logical commit point!).
    bool hasCommittedDel = (delSt == FileCheckResult::Valid);
    bool zeroSpaceDirectMode = false;

    if (!hasCommittedDel) {
        AudioDeleteRecord rec{};
        rec.slot = static_cast<uint8_t>(slot);
        rec.state = static_cast<uint8_t>(AudioDeleteState::Committed);
        rec.generation = 1u;
        uint8_t raw[AudioDeleteRecordBytes]{};
        serializeAudioDeleteRecord(rec, raw);

        bool wroteDel = false;
        if (fs.openWrite(delP)) {
            const size_t w = fs.write(raw, sizeof(raw));
            const bool cOk = fs.closeWrite();
            wroteDel = (w == sizeof(raw)) && cOk;
        }
        // Always re-read to distinguish "write returned false yet persisted" vs confirmed not written!
        AudioDeleteRecord verifyRec{};
        const FileCheckResult verSt = inspectAudioDeleteRecord(fs, slot, &verifyRec);
        if (verSt == FileCheckResult::Valid) {
            hasCommittedDel = true;
        } else if (isTransientOrUncertainCheck(verSt)) {
            // Cannot prove whether tombstone persisted -> do NOT touch official file!
            return CommitResult::Indeterminate;
        } else {
            // Tombstone definitively did NOT commit -> clean any partial .del!
            if (fs.probeExists(delP) == FileCheckResult::Valid) (void)fs.remove(delP);
            if (!wroteDel && bakEx == FileCheckResult::NotFound && tmpEx == FileCheckResult::NotFound &&
                fs.freeBytes() < StorageManager::MetadataReserveBytes) {
                // Extreme 0-byte LowSpace rescue: NO .bak or .tmp exists that could resurrect!
                zeroSpaceDirectMode = true;
            } else {
                // Original audio was NEVER touched -> safe Confirmed Failed!
                return CommitResult::Failed;
            }
        }
    }

    // Phase 3: Delete official .adp FIRST and verify!
    bool offGone = (offEx == FileCheckResult::NotFound);
    if (!offGone) {
        (void)fs.remove(offP);
        const FileCheckResult offAfter = fs.probeExists(offP);
        if (isTransientOrUncertainCheck(offAfter)) return CommitResult::Indeterminate;
        offGone = (offAfter == FileCheckResult::NotFound);
    }

    if (zeroSpaceDirectMode) {
        return offGone ? CommitResult::Success : CommitResult::Failed;
    }

    // Phase 4: Best-effort cleanup of .tmp and .bak (tombstone .del is already durably committed!).
    auto removeAndVerifyGone = [&](const char *p, FileCheckResult prevEx) -> bool {
        if (prevEx == FileCheckResult::NotFound) return true;
        (void)fs.remove(p);
        return fs.probeExists(p) == FileCheckResult::NotFound;
    };
    const bool tmpGone = removeAndVerifyGone(tmpP, tmpEx);
    const bool bakGone = removeAndVerifyGone(bakP, bakEx);

    // Phase 5: Remove .del tombstone ONLY when ALL THREE (.adp, .tmp, .bak) are confirmed NotFound!
    if (offGone && tmpGone && bakGone) {
        (void)fs.remove(delP);
        return CommitResult::Success;
    }
    if (offGone) {
        // Official .adp is confirmed gone AND committed .del remains on disk blocking ANY resurrection
        // of leftover .bak/.tmp across reboots! Next recoverAllAudioSlots() completes cleanup cleanly.
        return CommitResult::Success;
    }
    // Official .adp removal failed while .del is durably committed -> do NOT falsely claim disk space freed!
    return CommitResult::Indeterminate;
}

// Streaming transactional audio upload session (B02, B11, B17).
class AudioUploadSession {
public:
    static constexpr size_t SpaceHeadroomBytes = 32768u;

    bool begin(IAudioFS &fs, StorageState storageState, bool bakerBusy,
               const char *slotName, size_t declaredSizeHint = 0u) {
        abort(); // Clean up any unfinished prior session first!
        fsRef = &fs;
        slot = AudioSlotId::Invalid;
        lastError = AudioUploadError::Ok;
        lastCommit = CommitResult::Failed;
        writtenBytes = 0u;
        expectedBytes = 0u;
        expectedCrc = 0u;
        hdrFilled = 0u;
        hdrValidated = false;
        fileOpen = false;
        active = false;

        if (fs.isReadOnly() || storageState != StorageState::Ready) {
            lastError = (storageState == StorageState::LowSpace)
                      ? AudioUploadError::LowSpace : AudioUploadError::StorageNotReady;
            return false;
        }
        if (bakerBusy) {
            lastError = AudioUploadError::BakerBusy;
            return false;
        }
        slot = parseAudioSlotName(slotName);
        if (slot == AudioSlotId::Invalid) {
            lastError = AudioUploadError::InvalidSlot;
            return false;
        }
        maxBytes = audioSlotMaxBytes(slot);
        if (declaredSizeHint > maxBytes) {
            lastError = AudioUploadError::FileTooLarge;
            return false;
        }

        // B11 & B23: Check for pending delete tombstone FIRST so a newly uploaded track B is NEVER
        // deleted/masked by an older .del tombstone from a prior deletion of A!
        const char *offP = audioSlotOfficialPath(slot);
        const char *bakP = audioSlotBakPath(slot);
        const char *tmpP = audioSlotTmpPath(slot);
        const char *delP = audioSlotDelPath(slot);
        const FileCheckResult delSt = inspectAudioDeleteRecord(fs, slot, nullptr);
        if (delSt == FileCheckResult::Valid) {
            // Complete pending deletion cleanup and remove .del BEFORE allowing new upload!
            if (fs.probeExists(offP) == FileCheckResult::Valid) (void)fs.remove(offP);
            if (fs.probeExists(tmpP) == FileCheckResult::Valid) (void)fs.remove(tmpP);
            if (fs.probeExists(bakP) == FileCheckResult::Valid) (void)fs.remove(bakP);
            const bool allGone = (fs.probeExists(offP) == FileCheckResult::NotFound) &&
                                 (fs.probeExists(tmpP) == FileCheckResult::NotFound) &&
                                 (fs.probeExists(bakP) == FileCheckResult::NotFound);
            if (allGone) (void)fs.remove(delP);
            if (!allGone || fs.probeExists(delP) != FileCheckResult::NotFound) {
                lastError = AudioUploadError::RecoveryPending;
                return false;
            }
        } else if (delSt != FileCheckResult::NotFound) {
            lastError = AudioUploadError::RecoveryPending;
            return false;
        }

        // B11 #8: NEVER overwrite a slot that has an unrecovered .bak or uncertain official/backup state!
        const FileCheckResult offSt = inspectAdpWithRetry(fs, offP, maxBytes, nullptr, 1u);
        const FileCheckResult bakEx = fs.probeExists(bakP);
        if (isTransientOrUncertainCheck(offSt) || isTransientOrUncertainCheck(bakEx)) {
            lastError = AudioUploadError::RecoveryPending;
            return false;
        }
        if (offSt != FileCheckResult::Valid && bakEx == FileCheckResult::Valid) {
            // Sole backup waiting to be recovered -> refuse to start an upload that might clobber it!
            lastError = AudioUploadError::RecoveryPending;
            return false;
        }
        const FileCheckResult tmpEx = fs.probeExists(tmpP);
        if (isTransientOrUncertainCheck(tmpEx)) {
            lastError = AudioUploadError::RecoveryPending;
            return false;
        }
        if (offSt != FileCheckResult::Valid && tmpEx == FileCheckResult::Valid &&
            inspectAdpFileOnFs(fs, tmpP, maxBytes) == FileCheckResult::Valid) {
            // Verified uncommitted .tmp waiting to be recovered with no official file -> do not clobber!
            lastError = AudioUploadError::RecoveryPending;
            return false;
        }

        const size_t minNeed = (declaredSizeHint > 0u) ? declaredSizeHint : (sizeof(AdpHeader) + 1024u);
        if (fs.freeBytes() < minNeed + SpaceHeadroomBytes) {
            lastError = AudioUploadError::LowSpace;
            return false;
        }
        if (tmpEx == FileCheckResult::Valid) {
            if (!fs.remove(tmpP) && fs.probeExists(tmpP) != FileCheckResult::NotFound) {
                lastError = AudioUploadError::CreateFailed;
                return false;
            }
        }
        if (!fs.openWrite(tmpP)) {
            lastError = AudioUploadError::CreateFailed;
            return false;
        }
        fileOpen = true;
        active = true;
        return true;
    }

    bool writeChunk(const uint8_t *buf, size_t len) {
        if (!active || !fsRef || !fileOpen) return false;
        if (len == 0u) return true;
        if (!buf) {
            failAndCleanup(AudioUploadError::WriteFailed);
            return false;
        }
        // Accumulate full 16-byte AdpHeader even if split across tiny chunks (1B, 3B, 7B...)!
        if (!hdrValidated) {
            const size_t need = sizeof(AdpHeader) - hdrFilled;
            const size_t take = std::min<size_t>(need, len);
            std::memcpy(hdrBuf + hdrFilled, buf, take);
            hdrFilled += take;
            if (hdrFilled == sizeof(AdpHeader)) {
                const AudioUploadError he = validateAdpHeaderBytes(hdrBuf, maxBytes, &expectedBytes);
                if (he != AudioUploadError::Ok) {
                    failAndCleanup(he);
                    return false;
                }
                if (fsRef->freeBytes() + writtenBytes < expectedBytes + SpaceHeadroomBytes) {
                    failAndCleanup(AudioUploadError::LowSpace);
                    return false;
                }
                hdrValidated = true;
            }
        }
        if (writtenBytes > maxBytes || len > maxBytes - writtenBytes) {
            failAndCleanup(AudioUploadError::FileTooLarge);
            return false;
        }
        if (hdrValidated && writtenBytes + len > expectedBytes) {
            failAndCleanup(AudioUploadError::FileCorrupt);
            return false;
        }
        if (fsRef->write(buf, len) != len) {
            failAndCleanup(AudioUploadError::WriteFailed);
            return false;
        }
        expectedCrc = audioCrc32Update(expectedCrc, buf, len);
        writtenBytes += len;
        return true;
    }

    // Explicit transactional commit returning CommitResult (Success / Failed / Indeterminate).
    CommitResult commitEx() {
        if (!active || !fsRef) {
            if (lastError == AudioUploadError::Ok) lastError = AudioUploadError::Aborted;
            lastCommit = CommitResult::Failed;
            return lastCommit;
        }
        if (fileOpen) {
            const bool closeOk = fsRef->closeWrite();
            fileOpen = false;
            if (!closeOk) {
                failAndCleanup(AudioUploadError::WriteFailed);
                lastCommit = CommitResult::Failed;
                return lastCommit;
            }
        }
        const char *tmpP = audioSlotTmpPath(slot);
        const char *offP = audioSlotOfficialPath(slot);
        const char *bakP = audioSlotBakPath(slot);

        if (!hdrValidated || writtenBytes < sizeof(AdpHeader) + 64u) {
            failAndCleanup(AudioUploadError::FileTooShort);
            lastCommit = CommitResult::Failed;
            return lastCommit;
        }
        if (writtenBytes != expectedBytes) {
            failAndCleanup(AudioUploadError::FileCorrupt);
            lastCommit = CommitResult::Failed;
            return lastCommit;
        }

        // Full read-back format + streaming CRC32 verification of .tmp BEFORE touching official file!
        uint32_t tmpCrc = 0u;
        const FileCheckResult tmpVer = inspectAdpWithRetry(*fsRef, tmpP, maxBytes, &tmpCrc, 2u);
        if (tmpVer != FileCheckResult::Valid || tmpCrc != expectedCrc) {
            const AudioUploadError err = (tmpVer == FileCheckResult::InvalidFormat || tmpVer == FileCheckResult::UnsupportedVersion)
                                       ? AudioUploadError::FormatUnsupported
                                       : (tmpVer == FileCheckResult::InvalidSize && writtenBytes > maxBytes)
                                           ? AudioUploadError::FileTooLarge
                                           : AudioUploadError::FileCorrupt;
            failAndCleanup(err);
            lastCommit = CommitResult::Failed;
            return lastCommit;
        }

        // B23 safety check: refuse commit if a delete tombstone appeared concurrently!
        const char *delP = audioSlotDelPath(slot);
        if (fsRef->probeExists(delP) != FileCheckResult::NotFound) {
            failAndCleanup(AudioUploadError::RecoveryPending);
            lastCommit = CommitResult::Failed;
            return lastCommit;
        }

        // Step 1: Preserve existing official file as .bak so ANY subsequent failure keeps old music safe!
        bool movedToBak = false;
        uint32_t origCrc = 0u;
        const FileCheckResult offBefore = inspectAdpWithRetry(*fsRef, offP, maxBytes, &origCrc, 2u);
        if (isTransientOrUncertainCheck(offBefore)) {
            failAndCleanup(AudioUploadError::CommitFailed);
            lastCommit = CommitResult::Failed;
            return lastCommit;
        }
        if (offBefore != FileCheckResult::NotFound) {
            // Remove stale .bak ONLY if official is intact (or if no valid backup exists)
            const FileCheckResult bakEx = fsRef->probeExists(bakP);
            if (isTransientOrUncertainCheck(bakEx)) {
                failAndCleanup(AudioUploadError::CommitFailed);
                lastCommit = CommitResult::Failed;
                return lastCommit;
            }
            if (bakEx == FileCheckResult::Valid) {
                if (offBefore != FileCheckResult::Valid) {
                    // Never delete an existing backup when official is not valid!
                    failAndCleanup(AudioUploadError::RecoveryPending);
                    lastCommit = CommitResult::Failed;
                    return lastCommit;
                }
                if (!fsRef->remove(bakP) && fsRef->probeExists(bakP) != FileCheckResult::NotFound) {
                    failAndCleanup(AudioUploadError::CommitFailed);
                    lastCommit = CommitResult::Failed;
                    return lastCommit;
                }
            }
            const bool mvBakOk = fsRef->rename(offP, bakP);
            if (!mvBakOk) {
                // Re-inspect disk: rename may have actually happened despite returning false!
                const FileCheckResult offNow = inspectAdpWithRetry(*fsRef, offP, maxBytes, nullptr, 1u);
                const FileCheckResult bakNow = inspectAdpWithRetry(*fsRef, bakP, maxBytes, nullptr, 1u);
                if (offNow == FileCheckResult::Valid) {
                    // Original still in place -> confirmed failed cleanly!
                    failAndCleanup(AudioUploadError::CommitFailed);
                    lastCommit = CommitResult::Failed;
                    return lastCommit;
                }
                if (bakNow == FileCheckResult::Valid) {
                    // Old audio safely moved to .bak despite false return -> continue with movedToBak=true
                    movedToBak = true;
                } else {
                    // Uncertain state -> keep ALL files untouched, report Indeterminate!
                    active = false;
                    lastError = AudioUploadError::CommitIndeterminate;
                    lastCommit = CommitResult::Indeterminate;
                    return lastCommit;
                }
            } else {
                movedToBak = true;
            }
        }

        // Step 2: Promote verified .tmp -> official .adp
        const bool mvOffOk = fsRef->rename(tmpP, offP);
        uint32_t offAfterCrc = 0u;
        const FileCheckResult offAfter = inspectAdpWithRetry(*fsRef, offP, maxBytes, &offAfterCrc, 2u);

        if (offAfter == FileCheckResult::Valid && offAfterCrc == expectedCrc) {
            // CONFIRMED COMMITTED on disk (even if mvOffOk returned false)!
            if (movedToBak && fsRef->probeExists(bakP) == FileCheckResult::Valid) {
                (void)fsRef->remove(bakP);
            }
            if (fsRef->probeExists(tmpP) == FileCheckResult::Valid) {
                (void)fsRef->remove(tmpP);
            }
            active = false;
            lastError = AudioUploadError::Ok;
            lastCommit = CommitResult::Success;
            return lastCommit;
        }

        // Transient/uncertain readback after rename -> DO NOT delete .adp, .bak, or .tmp!
        if (isTransientOrUncertainCheck(offAfter)) {
            active = false;
            lastError = AudioUploadError::CommitIndeterminate;
            lastCommit = CommitResult::Indeterminate;
            return lastCommit;
        }

        // Official either missing (rename failed) or corrupt/wrong CRC -> attempt safe rollback from .bak!
        if (movedToBak) {
            if (offAfter != FileCheckResult::NotFound) {
                // Only remove corrupt official if .bak is confirmed valid!
                const FileCheckResult bakChk = inspectAdpWithRetry(*fsRef, bakP, maxBytes, nullptr, 1u);
                if (bakChk != FileCheckResult::Valid) {
                    active = false;
                    lastError = AudioUploadError::CommitIndeterminate;
                    lastCommit = CommitResult::Indeterminate;
                    return lastCommit;
                }
                (void)fsRef->remove(offP);
            }
            (void)fsRef->rename(bakP, offP);
            const FileCheckResult rbCheck = inspectAdpWithRetry(*fsRef, offP, maxBytes, nullptr, 2u);
            if (rbCheck == FileCheckResult::Valid) {
                // Original audio 100% restored -> safe to clean .tmp and report Confirmed Failed!
                failAndCleanup(AudioUploadError::CommitFailed);
                lastCommit = CommitResult::Failed;
                return lastCommit;
            }
            // Rollback rename ALSO failed -> STRICTLY PRESERVE .bak (and do NOT wipe everything)!
            // Remove .tmp ONLY if .bak is confirmed valid on disk so next boot recovers .bak unambiguously.
            if (inspectAdpWithRetry(*fsRef, bakP, maxBytes, nullptr, 1u) == FileCheckResult::Valid) {
                if (fsRef->probeExists(tmpP) == FileCheckResult::Valid) (void)fsRef->remove(tmpP);
            }
            active = false;
            lastError = AudioUploadError::CommitIndeterminate;
            lastCommit = CommitResult::Indeterminate;
            return lastCommit;
        }

        // No prior official file existed: clean uncommitted .tmp only if mvOffOk failed & offP is confirmed absent
        if (!mvOffOk && offAfter == FileCheckResult::NotFound) {
            failAndCleanup(AudioUploadError::CommitFailed);
            lastCommit = CommitResult::Failed;
            return lastCommit;
        }
        // Otherwise preserve state conservatively
        active = false;
        lastError = AudioUploadError::CommitIndeterminate;
        lastCommit = CommitResult::Indeterminate;
        return lastCommit;
    }

    // Backwards-compatible bool wrapper (true ONLY on confirmed CommitResult::Success).
    bool commit() {
        return commitEx() == CommitResult::Success;
    }

    void abort(AudioUploadError reason = AudioUploadError::Aborted) {
        if (fileOpen && fsRef) {
            fsRef->closeWrite();
            fileOpen = false;
        }
        if (active && fsRef && slot != AudioSlotId::Invalid) {
            const char *tmpP = audioSlotTmpPath(slot);
            if (tmpP && !fsRef->isReadOnly() && fsRef->probeExists(tmpP) == FileCheckResult::Valid) {
                (void)fsRef->remove(tmpP);
            }
        }
        if (active) {
            lastError = reason;
            lastCommit = CommitResult::Failed;
        }
        active = false;
    }

    bool isActive() const { return active; }
    AudioSlotId currentSlot() const { return slot; }
    AudioUploadError error() const { return lastError; }
    CommitResult lastCommitResult() const { return lastCommit; }
    size_t bytesWritten() const { return writtenBytes; }

private:
    void failAndCleanup(AudioUploadError err) {
        if (fileOpen && fsRef) {
            fsRef->closeWrite();
            fileOpen = false;
        }
        if (fsRef && slot != AudioSlotId::Invalid && !fsRef->isReadOnly()) {
            const char *tmpP = audioSlotTmpPath(slot);
            if (tmpP && fsRef->probeExists(tmpP) == FileCheckResult::Valid) {
                (void)fsRef->remove(tmpP);
            }
        }
        active = false;
        lastError = err;
    }

    IAudioFS *fsRef = nullptr;
    AudioSlotId slot = AudioSlotId::Invalid;
    AudioUploadError lastError = AudioUploadError::Ok;
    CommitResult lastCommit = CommitResult::Failed;
    size_t maxBytes = 0u;
    size_t writtenBytes = 0u;
    size_t expectedBytes = 0u;
    uint32_t expectedCrc = 0u;
    uint8_t hdrBuf[sizeof(AdpHeader)]{};
    size_t hdrFilled = 0u;
    bool hdrValidated = false;
    bool fileOpen = false;
    bool active = false;
};

#ifdef ARDUINO
class FfatAudioFS : public IAudioFS {
public:
    void bindStorageGuard(const StorageManager *sm) { storageGuard = sm; }

    bool isReadOnly() const override {
        if (!storageGuard) return false;
        const auto st = storageGuard->currentState();
        return !storageGuard->isMounted() || st == StorageState::ReadOnly ||
               st == StorageState::RecoveryRequired || st == StorageState::MountFailed ||
               st == StorageState::Uninitialized;
    }
    // B22: Direct POSIX ::stat("/ffat" + path) with errno classification!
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
    bool openWrite(const char *path) override {
        if (isReadOnly()) return false;
        if (wrFile) wrFile.close();
        if (!path) return false;
        wrFile = FFat.open(path, FILE_WRITE);
        return bool(wrFile);
    }
    size_t write(const uint8_t *data, size_t len) override {
        if (isReadOnly() || !wrFile || !data || len == 0u) return 0u;
        return wrFile.write(data, len);
    }
    bool closeWrite() override {
        if (!wrFile) return true;
        wrFile.flush();
        wrFile.close();
        return true;
    }
    FileCheckResult openReadChecked(const char *path) override {
        if (rdFile) rdFile.close();
        if (!path) return FileCheckResult::InvalidFormat;
        const FileProbeResult pr = probeFfatFile(storageGuard, path, false);
        if (pr.status != FileCheckResult::Valid) return pr.status;
        errno = 0;
        rdFile = FFat.open(path, FILE_READ);
        if (!rdFile) {
            const int err = errno;
            return classifyPosixOpenError(storageGuard ? storageGuard->isMounted() : true, err);
        }
        return FileCheckResult::Valid;
    }
    bool openRead(const char *path) override {
        return openReadChecked(path) == FileCheckResult::Valid;
    }
    FileCheckResult readChecked(uint8_t *dst, size_t len, size_t &outRead) override {
        outRead = 0u;
        if (!rdFile || !dst || len == 0u) return FileCheckResult::IoError;
        outRead = rdFile.read(dst, len);
        return FileCheckResult::Valid;
    }
    size_t read(uint8_t *dst, size_t len) override {
        if (!rdFile || !dst || len == 0u) return 0u;
        return rdFile.read(dst, len);
    }
    void closeRead() override {
        if (rdFile) rdFile.close();
    }
    bool rename(const char *from, const char *to) override {
        if (isReadOnly()) return false;
        return from && to && FFat.rename(from, to);
    }
    bool remove(const char *path) override {
        if (isReadOnly()) return false;
        return path && FFat.remove(path);
    }

private:
    const StorageManager *storageGuard = nullptr;
    File wrFile;
    File rdFile;
};
#endif

} // namespace aquarium
