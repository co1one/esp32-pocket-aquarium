#pragma once
#include <cstdint>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#ifdef ARDUINO
#include <FFat.h>
#include <esp_partition.h>
#include <sys/stat.h>
#endif

namespace aquarium {

// v43.9.1 Unified FFat storage health, granular permissions & non-destructive mount state machine
// (B01, B16, B17, B19). NEVER auto-formats on mount failure; protects existing Polaroids and custom audio!

enum class StorageState : uint8_t {
    Uninitialized = 0,
    Mounting,
    Ready,
    ReadOnly,
    MountFailed,
    LowSpace,
    RecoveryRequired
};

// Section 4.2: Explicit file inspection error taxonomy — NEVER conflate transient I/O errors with corruption!
enum class FileCheckResult : uint8_t {
    Valid = 0,
    NotFound,
    IoError,
    ShortRead,
    InvalidSize,
    InvalidFormat,
    ChecksumMismatch,
    UnsupportedVersion,
    Busy,
    OutOfMemory,
    Unknown
};

inline bool isTransientOrUncertainCheck(FileCheckResult r) {
    return r == FileCheckResult::IoError || r == FileCheckResult::ShortRead ||
           r == FileCheckResult::Busy || r == FileCheckResult::OutOfMemory ||
           r == FileCheckResult::Unknown;
}

inline bool isDefinitiveCorruptionCheck(FileCheckResult r) {
    return r == FileCheckResult::InvalidSize || r == FileCheckResult::InvalidFormat ||
           r == FileCheckResult::ChecksumMismatch || r == FileCheckResult::UnsupportedVersion;
}

inline const char *fileCheckResultAscii(FileCheckResult r) {
    switch (r) {
        case FileCheckResult::Valid:              return "VALID";
        case FileCheckResult::NotFound:           return "NOT_FOUND";
        case FileCheckResult::IoError:            return "IO_ERR";
        case FileCheckResult::ShortRead:          return "SHORT_READ";
        case FileCheckResult::InvalidSize:        return "BAD_SIZE";
        case FileCheckResult::InvalidFormat:      return "BAD_FMT";
        case FileCheckResult::ChecksumMismatch:   return "CRC_ERR";
        case FileCheckResult::UnsupportedVersion: return "UNSUP_VER";
        case FileCheckResult::Busy:               return "BUSY";
        case FileCheckResult::OutOfMemory:        return "OOM";
        default:                                  return "UNKNOWN";
    }
}

// Section 4.4 / B14: Explicit transaction commit result.
enum class CommitResult : uint8_t {
    Success = 0,       // Confirmed persisted & verified on storage
    Failed,            // Confirmed NOT committed; previous state remains intact
    Indeterminate      // Persisted state uncertain; caller MUST NOT overwrite or falsely report success/fail!
};

inline const char *commitResultAscii(CommitResult r) {
    switch (r) {
        case CommitResult::Success:       return "SUCCESS";
        case CommitResult::Failed:        return "FAILED";
        case CommitResult::Indeterminate: return "INDETERMINATE";
        default:                          return "UNKNOWN";
    }
}

inline const char *commitResultZh(CommitResult r) {
    switch (r) {
        case CommitResult::Success:       return "操作成功";
        case CommitResult::Failed:        return "操作失败";
        case CommitResult::Indeterminate: return "操作结果待确认，请稍后重新读取";
        default:                          return "状态未知";
    }
}

// B17 & B24: Strict separation of physical read-only inspection, low-space user-delete-only, and full auto-repair!
enum class RecoveryMode : uint8_t {
    InspectOnly = 0, // ReadOnly / RecoveryRequired / MountFailed / ultra-low space -> 0 writes, NO save/delete
    DeleteOnly,      // LowSpace with metadata headroom -> 0 auto-repairs/migrations on boot, ALLOWS user photo delete!
    RepairAllowed    // Ready -> full read/write/delete/auto-repair
};

// B24: Orthogonal storage access policy separating FS writability, auto-maintenance, and user-initiated actions.
struct GalleryAccessPolicy {
    bool allowRead = false;
    bool allowCreate = false;
    bool allowDelete = false;
    bool allowMetadataCommit = false;
    bool allowAutoRepair = false;
    bool allowCleanup = false;
};

// B19: Explicit outcome distinguishing non-destructive remount, preserving existing FS,
// proven-blank auto-init (100% erased 0xFF flash), and user-confirmed blank init.
enum class StorageInitOutcome : uint8_t {
    None = 0,
    RemountOk,
    AlreadyInitializedPreserved,
    InitializedFresh,
    AutoInitializedBlank,
    AutoRecoveredFormat,
    ConfirmRequired,
    BusyTimeout,
    Failed
};

inline const char *storageInitOutcomeAscii(StorageInitOutcome o) {
    switch (o) {
        case StorageInitOutcome::None:                        return "NONE";
        case StorageInitOutcome::RemountOk:                   return "REMOUNT_OK";
        case StorageInitOutcome::AlreadyInitializedPreserved: return "ALREADY_INIT_PRESERVED";
        case StorageInitOutcome::InitializedFresh:            return "INIT_FRESH";
        case StorageInitOutcome::AutoInitializedBlank:        return "AUTO_INIT_BLANK";
        case StorageInitOutcome::AutoRecoveredFormat:         return "AUTO_RECOVER_FORMAT";
        case StorageInitOutcome::ConfirmRequired:             return "CONFIRM_REQUIRED";
        case StorageInitOutcome::BusyTimeout:                 return "BUSY_TIMEOUT";
        case StorageInitOutcome::Failed:                      return "FAILED";
        default:                                              return "UNKNOWN";
    }
}

inline const char *storageInitOutcomeZh(StorageInitOutcome o) {
    switch (o) {
        case StorageInitOutcome::None:                        return "无";
        case StorageInitOutcome::RemountOk:                   return "重新挂载成功";
        case StorageInitOutcome::AlreadyInitializedPreserved: return "检测到已有正常文件系统，已保留全部数据";
        case StorageInitOutcome::InitializedFresh:            return "空白分区初始化完成";
        case StorageInitOutcome::AutoInitializedBlank:        return "检测到全新纯空白分区，已自动初始化";
        case StorageInitOutcome::AutoRecoveredFormat:         return "存储无法挂载，已自动重建空白文件系统";
        case StorageInitOutcome::ConfirmRequired:             return "需要明确确认口令";
        case StorageInitOutcome::BusyTimeout:                 return "存储正忙，已取消操作以保护数据";
        case StorageInitOutcome::Failed:                      return "存储操作失败";
        default:                                              return "未知";
    }
}

// Pure byte-exact NOR flash erased-state verifier: returns true ONLY if len > 0 and EVERY byte is 0xFF.
inline bool isBufferAllErasedFF(const uint8_t *buf, size_t len) {
    if (!buf || len == 0u) return false;
    for (size_t i = 0u; i < len; ++i) {
        if (buf[i] != 0xFFu) return false;
    }
    return true;
}

inline const char *storageStateAscii(StorageState st) {
    switch (st) {
        case StorageState::Uninitialized:    return "UNINIT";
        case StorageState::Mounting:         return "MOUNTING";
        case StorageState::Ready:            return "READY";
        case StorageState::ReadOnly:         return "READONLY";
        case StorageState::MountFailed:      return "MOUNT_FAIL";
        case StorageState::LowSpace:         return "LOW_SPACE";
        case StorageState::RecoveryRequired: return "RECOVERY";
        default:                             return "UNKNOWN";
    }
}

inline const char *storageStateZh(StorageState st) {
    switch (st) {
        case StorageState::Uninitialized:    return "未初始化";
        case StorageState::Mounting:         return "正在挂载";
        case StorageState::Ready:            return "正常就绪";
        case StorageState::ReadOnly:         return "只读保护";
        case StorageState::MountFailed:      return "挂载失败(需检查/安全重试)";
        case StorageState::LowSpace:         return "空间不足(可删除音乐或照片释放)";
        case StorageState::RecoveryRequired: return "存储需要恢复(已暂停写入保护数据)";
        default:                             return "状态未知";
    }
}

// Explicit confirmation phrase required ONLY when initializing an unmountable/blank partition (B19).
constexpr const char StorageFormatConfirmToken[] = "CONFIRM_FORMAT_FFAT";

// Abstract storage backend interface enabling deterministic host-side fault injection.
class IStorageBackend {
public:
    virtual ~IStorageBackend() = default;
    virtual bool mount(bool formatOnFail) = 0;
    virtual void unmount() = 0;
    virtual bool exists(const char *path) = 0;
    virtual bool mkdir(const char *path) = 0;
    virtual bool remove(const char *path) = 0;
    virtual bool probeWritable(const char *probePath) = 0;
    virtual bool isReadOnlyBackend() const { return false; }
    virtual size_t totalBytes() const = 0;
    virtual size_t usedBytes() const = 0;
    virtual size_t freeBytes() const {
        const size_t tot = totalBytes();
        const size_t used = usedBytes();
        return tot > used ? (tot - used) : 0u;
    }
    virtual void delayBeforeRetry(uint32_t ms) { (void)ms; }
    // Read-only full-partition blank verifier: returns true ONLY when hardware proves 100% of
    // the backing flash partition is erased 0xFF (strictly zero user data possible).
    // Conservative default is false so corrupted or unknown partitions NEVER auto-format!
    virtual bool isPartitionProvenBlank() { return false; }
};

class StorageManager {
public:
    static constexpr size_t LowSpaceThresholdBytes = 196608u; // 192 KB floor before flagging LowSpace
    static constexpr size_t WriteReserveBytes      = 32768u;  // 32 KB FAT cluster/metadata headroom for new files
    static constexpr size_t MetadataReserveBytes   = 4096u;   // 4 KB minimum headroom for metadata-only delete commit
    static constexpr uint8_t DefaultMaxRetries     = 3u;

    // Non-destructive mount entry point by default (autoFormatOnPersistentFail = false).
    // When autoFormatOnPersistentFail = true (consumer cold-boot UX), still attempts maxRetries
    // non-destructive mount(false) calls FIRST to preserve 100% of healthy data, and ONLY if ALL
    // retries fail on a writable backend does it automatically initialize/format the unmountable
    // partition so photos & audio work immediately without requiring manual Settings repair.
    bool begin(IStorageBackend &be, uint8_t maxRetries = DefaultMaxRetries,
               bool autoFormatOnPersistentFail = false) {
        if (mounted && (state == StorageState::Ready || state == StorageState::LowSpace)) {
            refreshSpace(be);
            return true;
        }
        state = StorageState::Mounting;
        mountAttempts = 0;
        lastErr = "NONE";
        const uint8_t tries = maxRetries == 0u ? 1u : maxRetries;
        // Check pure-blank 0xFF BEFORE mount(false) when strict blank-only mode is active:
        // ESP-IDF's esp_vfs_fat_spiflash_mount_rw_wl() calls wl_mount() before FAT mount and
        // writes Wear-Levelling metadata sectors into the tail of a blank partition even when
        // format_if_mount_failed=false!
        bool provenBlankBeforeMount = false;
        if (!autoFormatOnPersistentFail && !be.isReadOnlyBackend()) {
            provenBlankBeforeMount = be.isPartitionProvenBlank();
        }
        bool ok = false;
        for (uint8_t i = 0; i < tries; ++i) {
            ++mountAttempts;
            if (i > 0u) be.delayBeforeRetry(40u);
            if (be.mount(false)) {
                ok = true;
                break;
            }
        }
        StorageInitOutcome autoOutcome = StorageInitOutcome::None;
        if (!ok && !be.isReadOnlyBackend()) {
            if (autoFormatOnPersistentFail || provenBlankBeforeMount) {
                if (be.mount(true)) {
                    ok = true;
                    autoOutcome = provenBlankBeforeMount
                        ? StorageInitOutcome::AutoInitializedBlank
                        : StorageInitOutcome::AutoRecoveredFormat;
                } else {
                    mounted = false;
                    totalB = usedB = freeB = 0u;
                    state = StorageState::MountFailed;
                    lastErr = autoFormatOnPersistentFail ? "AUTO_FMT_FAIL" : "BLANK_INIT_FAIL";
                    lastOutcome = StorageInitOutcome::Failed;
                    return false;
                }
            }
        }
        if (!ok) {
            mounted = false;
            totalB = usedB = freeB = 0u;
            state = StorageState::MountFailed;
            lastErr = "MOUNT_FAIL";
            return false;
        }
        mounted = true;
        refreshSpace(be);

        // B17: Respect read-only backend IMMEDIATELY before attempting any mkdir/probe write!
        if (be.isReadOnlyBackend()) {
            state = StorageState::ReadOnly;
            lastErr = "READONLY";
            return false;
        }

        // Ensure required subdirectories non-destructively (never delete existing files!).
        const bool polExists = be.exists("/polaroids");
        const bool audExists = be.exists("/audio");
        if (!polExists || !audExists) {
            if (freeB < MetadataReserveBytes) {
                state = StorageState::LowSpace;
                lastErr = "LOW_SPACE";
                return false;
            }
            const bool polOk = polExists || be.mkdir("/polaroids");
            const bool audOk = audExists || be.mkdir("/audio");
            if (!polOk || !audOk) {
                state = (freeB < WriteReserveBytes) ? StorageState::LowSpace : StorageState::RecoveryRequired;
                lastErr = (state == StorageState::LowSpace) ? "LOW_SPACE" : "DIR_PREP_FAIL";
                return false;
            }
            refreshSpace(be);
        }

        if (freeB < LowSpaceThresholdBytes) {
            // Even in LowSpace, verify whether FS is read-only if we have >=1 sector; do not block LowSpace delete!
            if (freeB >= MetadataReserveBytes && !be.probeWritable("/.aq_probe")) {
                state = StorageState::ReadOnly;
                lastErr = "READONLY";
                return false;
            }
            state = StorageState::LowSpace;
            lastErr = "LOW_SPACE";
            if (autoOutcome != StorageInitOutcome::None) lastOutcome = autoOutcome;
            return true;
        }
        if (!be.probeWritable("/.aq_probe")) {
            state = StorageState::ReadOnly;
            lastErr = "READONLY";
            return false;
        }
        state = StorageState::Ready;
        lastErr = "NONE";
        if (autoOutcome != StorageInitOutcome::None) lastOutcome = autoOutcome;
        return true;
    }

    // B19 Operation 1: Non-destructive remount — NEVER formats, NEVER deletes user files!
    bool retryMount(IStorageBackend &be, uint8_t maxRetries = 2u) {
        if (mounted) {
            be.unmount();
            mounted = false;
        }
        const bool ok = begin(be, maxRetries);
        lastOutcome = ok ? StorageInitOutcome::RemountOk : StorageInitOutcome::Failed;
        return ok;
    }

    // B19 Operation 2: Safe blank-partition initialization.
    // 1. ALWAYS attempts non-destructive mount(false) first.
    // 2. If a valid filesystem already exists, PRESERVES all existing user data and returns
    //    AlreadyInitializedPreserved (NEVER falsely claims data was wiped!).
    // 3. ONLY if mount(false) fails AND confirmToken matches StorageFormatConfirmToken does it
    //    initialize the unmountable/blank partition via mount(true).
    StorageInitOutcome initializeBlankStorage(IStorageBackend &be, const char *confirmToken) {
        if (!confirmToken || std::strcmp(confirmToken, StorageFormatConfirmToken) != 0) {
            lastOutcome = StorageInitOutcome::ConfirmRequired;
            lastErr = "CONFIRM_REQUIRED";
            return lastOutcome;
        }
        if (mounted) {
            be.unmount();
            mounted = false;
        }
        // Step 1: Non-destructive check — preserve existing valid filesystem!
        if (begin(be, 1u) || mounted) {
            lastOutcome = StorageInitOutcome::AlreadyInitializedPreserved;
            return lastOutcome;
        }
        // Step 2: Partition genuinely failed non-destructive mount -> initialize with explicit confirmation!
        state = StorageState::Mounting;
        if (!be.mount(true)) {
            mounted = false;
            totalB = usedB = freeB = 0u;
            state = StorageState::MountFailed;
            lastErr = "INIT_MOUNT_FAIL";
            lastOutcome = StorageInitOutcome::Failed;
            return lastOutcome;
        }
        mounted = true;
        refreshSpace(be);
        const bool polDirOk = be.exists("/polaroids") || be.mkdir("/polaroids");
        const bool audDirOk = be.exists("/audio") || be.mkdir("/audio");
        if (!polDirOk || !audDirOk) {
            state = StorageState::RecoveryRequired;
            lastErr = "INIT_DIR_FAIL";
            lastOutcome = StorageInitOutcome::Failed;
            return lastOutcome;
        }
        refreshSpace(be);
        state = (freeB < LowSpaceThresholdBytes) ? StorageState::LowSpace : StorageState::Ready;
        lastErr = (state == StorageState::Ready) ? "NONE" : "LOW_SPACE";
        lastOutcome = StorageInitOutcome::InitializedFresh;
        return lastOutcome;
    }

    // Compatibility wrapper over initializeBlankStorage (preserves existing data if already mountable!).
    bool formatWithExplicitConfirmation(IStorageBackend &be, const char *confirmToken) {
        const StorageInitOutcome out = initializeBlankStorage(be, confirmToken);
        return (out == StorageInitOutcome::InitializedFresh ||
                out == StorageInitOutcome::AlreadyInitializedPreserved) && isWritable();
    }

    void refreshSpace(const IStorageBackend &be) {
        if (!mounted) {
            totalB = usedB = freeB = 0u;
            return;
        }
        totalB = be.totalBytes();
        usedB = be.usedBytes();
        freeB = be.freeBytes();
        if (state == StorageState::Ready && freeB < LowSpaceThresholdBytes) {
            state = StorageState::LowSpace;
            lastErr = "LOW_SPACE";
        } else if (state == StorageState::LowSpace && freeB >= LowSpaceThresholdBytes) {
            state = StorageState::Ready;
            if (std::strcmp(lastErr, "LOW_SPACE") == 0) lastErr = "NONE";
        }
    }

    void markWriteFailure(const IStorageBackend &be, const char *errTag = "WRITE_FAIL") {
        ++writeFailures;
        if (errTag && errTag[0]) lastErr = errTag;
        refreshSpace(be);
        if (mounted && freeB < WriteReserveBytes && state == StorageState::Ready) {
            state = StorageState::LowSpace;
        } else if (writeFailures >= 3u && state == StorageState::Ready) {
            state = StorageState::RecoveryRequired;
        }
    }

    void noteWriteSuccess(const IStorageBackend &be) {
        writeFailures = 0u;
        refreshSpace(be);
        if (state == StorageState::Ready) lastErr = "NONE";
    }

    void noteMaintenanceBusy() {
        lastOutcome = StorageInitOutcome::BusyTimeout;
        lastErr = "MAINT_BUSY";
    }

    void enterRecoveryRequired(const char *errTag = "RECOVERY_REQ") {
        if (mounted && (state == StorageState::Ready || state == StorageState::LowSpace)) {
            state = StorageState::RecoveryRequired;
        }
        if (errTag && errTag[0]) lastErr = errTag;
    }

    // B16 & B17: Granular operation permission matrix.
    bool canRead() const {
        return mounted && (state == StorageState::Ready || state == StorageState::LowSpace ||
                           state == StorageState::ReadOnly || state == StorageState::RecoveryRequired);
    }
    bool canCreate(size_t bytes) const {
        return mounted && state == StorageState::Ready && hasSpaceFor(bytes);
    }
    bool canReplace(size_t bytes) const {
        return mounted && state == StorageState::Ready && hasSpaceFor(bytes);
    }
    // B16: Allow deleting custom audio / releasing space in BOTH Ready and LowSpace; strictly FORBID in ReadOnly/RecoveryRequired!
    bool canDelete() const {
        return mounted && (state == StorageState::Ready || state == StorageState::LowSpace);
    }
    // B16: Allow committing compact metadata (e.g. 240B photo-delete index) in LowSpace IF >= 4KB + bytes remain!
    bool canCommitMetadata(size_t bytes) const {
        if (!mounted) return false;
        if (state == StorageState::Ready) return freeB >= bytes + MetadataReserveBytes;
        if (state == StorageState::LowSpace) return freeB >= bytes + MetadataReserveBytes;
        return false;
    }
    bool canRecover() const {
        return mounted && state == StorageState::Ready;
    }
    bool canAutoGenerateAssets() const {
        return mounted && state == StorageState::Ready;
    }
    // B24: Computes full orthogonal access policy separating FS capability, auto-repair, and user-initiated delete!
    GalleryAccessPolicy galleryAccessPolicy(size_t metaBytes = 240u) const {
        GalleryAccessPolicy p{};
        p.allowRead = canRead();
        if (!mounted) return p;
        if (state == StorageState::Ready) {
            p.allowCreate = hasSpaceFor(153600u);
            p.allowDelete = true;
            p.allowMetadataCommit = canCommitMetadata(metaBytes);
            p.allowAutoRepair = true;
            p.allowCleanup = true;
        } else if (state == StorageState::LowSpace) {
            // LowSpace: NO new photos, NO auto-repair/migrations/asset baking,
            // YES explicit user deletion whenever metadata headroom (>= 4KB + metaBytes) is available!
            p.allowCreate = false;
            p.allowMetadataCommit = canCommitMetadata(metaBytes);
            p.allowDelete = p.allowMetadataCommit;
            p.allowAutoRepair = false;
            p.allowCleanup = false;
        }
        return p;
    }
    RecoveryMode recommendedRecoveryMode() const {
        if (canRecover()) return RecoveryMode::RepairAllowed;
        if (state == StorageState::LowSpace && canDelete() && canCommitMetadata(240u)) {
            return RecoveryMode::DeleteOnly;
        }
        return RecoveryMode::InspectOnly;
    }

    // Legacy compatibility accessors
    StorageState currentState() const { return state; }
    bool isMounted() const { return mounted; }
    bool isReadable() const { return canRead(); }
    bool isWritable() const { return mounted && state == StorageState::Ready; }
    bool hasSpaceFor(size_t requiredBytes) const {
        if (!mounted || (state != StorageState::Ready && state != StorageState::LowSpace)) return false;
        if (requiredBytes > totalB) return false;
        return freeB >= requiredBytes + WriteReserveBytes;
    }
    bool canWriteBytes(size_t requiredBytes) const {
        return canCreate(requiredBytes);
    }
    size_t totalBytes() const { return totalB; }
    size_t usedBytes() const { return usedB; }
    size_t freeBytes() const { return freeB; }
    uint32_t totalKb() const { return static_cast<uint32_t>(totalB / 1024u); }
    uint32_t usedKb() const { return static_cast<uint32_t>(usedB / 1024u); }
    uint32_t freeKb() const { return static_cast<uint32_t>(freeB / 1024u); }
    uint8_t lastMountAttempts() const { return mountAttempts; }
    uint32_t consecutiveWriteFailures() const { return writeFailures; }
    const char *lastErrorCode() const { return lastErr ? lastErr : "NONE"; }
    StorageInitOutcome lastInitOutcome() const { return lastOutcome; }

private:
    StorageState state = StorageState::Uninitialized;
    bool mounted = false;
    size_t totalB = 0;
    size_t usedB = 0;
    size_t freeB = 0;
    uint8_t mountAttempts = 0;
    uint32_t writeFailures = 0;
    const char *lastErr = "NONE";
    StorageInitOutcome lastOutcome = StorageInitOutcome::None;
};

#ifdef ARDUINO
class FfatStorageBackend : public IStorageBackend {
public:
    bool mount(bool formatOnFail) override {
        if (FFat.begin(formatOnFail, "/ffat", 6)) return true;
        if (!formatOnFail) return false;
        // Fallback 1: quick logical FAT wipe via FFat.format(false) in case corrupt boot sector
        // returned an error other than FR_NO_FILESYSTEM.
        FFat.end();
        if (FFat.format(false) && FFat.begin(true, "/ffat", 6)) return true;
        // Fallback 2: erase head 64 KB + tail 256 KB (covers all ESP-IDF Wear-Levelling cfg/state
        // sectors on a 10 MB ffat partition + FAT boot/table head) in case foreign factory firmware
        // left incompatible non-WL bytes that prevent wl_mount() from initializing.
        FFat.end();
        const esp_partition_t *part = esp_partition_find_first(
            ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_FAT, "ffat");
        if (part && part->size >= 65536u) {
            constexpr size_t SectorSize = 4096u;
            constexpr size_t ChunkSize  = 65536u;
            constexpr size_t HeadWipe   = 65536u;
            constexpr size_t TailWipe   = 262144u; // 256 KB > ~96 KB WL state1+state2+cfg+temp+dummy
            const size_t partAligned = part->size & ~(SectorSize - 1u);
            const size_t headLen = (partAligned < HeadWipe) ? partAligned : HeadWipe;
            for (size_t off = 0u; off < headLen; off += ChunkSize) {
                const size_t len = (headLen - off > ChunkSize) ? ChunkSize : (headLen - off);
                if (esp_partition_erase_range(part, off, len) != ESP_OK) return false;
                delay(1);
            }
            if (partAligned > headLen) {
                const size_t tailWant = (partAligned - headLen < TailWipe) ? (partAligned - headLen) : TailWipe;
                const size_t tailLen  = tailWant & ~(SectorSize - 1u);
                const size_t tailStart = (partAligned - tailLen) & ~(SectorSize - 1u);
                for (size_t off = tailStart; off < partAligned; off += ChunkSize) {
                    const size_t len = (partAligned - off > ChunkSize) ? ChunkSize : (partAligned - off);
                    if (esp_partition_erase_range(part, off, len) != ESP_OK) return false;
                    delay(1);
                }
            }
            return FFat.begin(true, "/ffat", 6);
        }
        return false;
    }
    void unmount() override {
        FFat.end();
    }
    bool exists(const char *path) override {
        if (!path || path[0] != '/') return false;
        char full[128];
        const size_t rLen = std::strlen(path);
        if (5u + rLen + 1u > sizeof(full)) return false;
        std::memcpy(full, "/ffat", 5u);
        std::memcpy(full + 5u, path, rLen + 1u);
        struct stat st{};
        return ::stat(full, &st) == 0;
    }
    bool mkdir(const char *path) override {
        return path && FFat.mkdir(path);
    }
    bool remove(const char *path) override {
        return path && FFat.remove(path);
    }
    bool probeWritable(const char *probePath) override {
        if (!probePath) return false;
        File f = FFat.open(probePath, FILE_WRITE);
        if (!f) return false;
        const uint8_t tag = 0xA5u;
        const bool ok = (f.write(&tag, 1u) == 1u);
        f.flush();
        f.close();
        FFat.remove(probePath);
        return ok;
    }
    size_t totalBytes() const override { return FFat.totalBytes(); }
    size_t usedBytes() const override { return FFat.usedBytes(); }
    size_t freeBytes() const override { return FFat.freeBytes(); }
    void delayBeforeRetry(uint32_t ms) override { delay(ms); }
    // Read-only full scan of the entire 9.9 MB "ffat" NOR flash partition (~200ms if blank, <0.1ms if non-blank).
    // Returns true ONLY when every single byte in the partition is erased 0xFF (zero historical user data).
    bool isPartitionProvenBlank() override {
        const esp_partition_t *part = esp_partition_find_first(
            ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_FAT, "ffat");
        if (!part || part->size == 0u) return false;
        constexpr size_t HeapChunk = 4096u;
        uint8_t *heapBuf = static_cast<uint8_t *>(std::malloc(HeapChunk));
        uint8_t stackFallback[512];
        uint8_t *buf = heapBuf ? heapBuf : stackFallback;
        const size_t chunkCap = heapBuf ? HeapChunk : sizeof(stackFallback);
        bool allErased = true;
        size_t off = 0u;
        while (off < part->size) {
            const size_t n = (part->size - off > chunkCap) ? chunkCap : (part->size - off);
            if (esp_partition_read(part, off, buf, n) != ESP_OK || !isBufferAllErasedFF(buf, n)) {
                allErased = false;
                break;
            }
            off += n;
            if ((off & 0x3FFFFu) == 0u) delay(1);
        }
        if (heapBuf) std::free(heapBuf);
        return allErased;
    }
};
#endif

} // namespace aquarium
