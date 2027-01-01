#pragma once
// Pocket Crayon Aquarium V43.9.3 (B30) — Real-Time Per-Slot Audio Diagnostics & Tracker
// Pure C++17, zero heap allocation, strictly read-only inspection (0 file mutations!),
// separates current active slot anomalies from historical cumulative failure counts.

#include <cstdint>
#include "audio_upload_session.h"

namespace aquarium {

enum class AudioSlotState : uint8_t {
    Empty = 0,
    Ready,
    Uploading,
    RecoveryPending,
    DeletePending,
    CleanupPending,
    Corrupt,
    Unknown
};

inline const char *audioSlotStateAscii(AudioSlotState s) {
    switch (s) {
        case AudioSlotState::Empty:           return "EMPTY";
        case AudioSlotState::Ready:           return "READY";
        case AudioSlotState::Uploading:       return "UPLOADING";
        case AudioSlotState::RecoveryPending: return "RECOVERY_PENDING";
        case AudioSlotState::DeletePending:   return "DELETE_PENDING";
        case AudioSlotState::CleanupPending:  return "CLEANUP_PENDING";
        case AudioSlotState::Corrupt:         return "CORRUPT";
        case AudioSlotState::Unknown:         return "UNKNOWN";
        default:                              return "UNKNOWN";
    }
}

inline const char *audioSlotStateZh(AudioSlotState s) {
    switch (s) {
        case AudioSlotState::Empty:           return "空槽";
        case AudioSlotState::Ready:           return "可播放";
        case AudioSlotState::Uploading:       return "上传中";
        case AudioSlotState::RecoveryPending: return "待恢复";
        case AudioSlotState::DeletePending:   return "待确认删除";
        case AudioSlotState::CleanupPending:  return "待清理残留";
        case AudioSlotState::Corrupt:         return "已损坏";
        case AudioSlotState::Unknown:         return "状态未知";
        default:                              return "状态未知";
    }
}

struct AudioSlotDiagnostics {
    AudioSlotId slot = AudioSlotId::Invalid;
    AudioSlotState state = AudioSlotState::Empty;
    bool hasOfficial = false;
    bool hasBackup = false;
    bool hasTemp = false;
    bool hasDeleteRecord = false;
    bool playable = false;
    bool pendingRecovery = false;
    bool pendingCleanup = false;
    bool corrupt = false;
    bool hadIoError = false;
    FileCheckResult officialStatus = FileCheckResult::NotFound;
    FileCheckResult deleteStatus = FileCheckResult::NotFound;
};

// Lightweight read-only single-slot inspection (NEVER writes, renames, or deletes any file!).
// Inspects .del (24B) + .adp header/size (16B) + .bak/.tmp presence/header without streaming full audio bodies.
inline FileCheckResult inspectAdpHeaderQuick(IAudioFS &fs, const char *path, size_t maxBytes) {
    if (!path) return FileCheckResult::InvalidFormat;
    size_t sz = 0u;
    const FileCheckResult st = fs.statFile(path, sz);
    if (st != FileCheckResult::Valid) return st;
    if (sz < sizeof(AdpHeader) + 64u || sz > maxBytes) return FileCheckResult::InvalidSize;
    const FileCheckResult op = fs.openReadChecked(path);
    if (op != FileCheckResult::Valid) return op;
    uint8_t hdrBytes[sizeof(AdpHeader)]{};
    size_t got = 0u;
    const FileCheckResult rd = fs.readChecked(hdrBytes, sizeof(hdrBytes), got);
    fs.closeRead();
    if (rd != FileCheckResult::Valid) return rd;
    if (got != sizeof(hdrBytes)) return FileCheckResult::ShortRead;
    size_t expectedBytes = 0u;
    const AudioUploadError err = validateAdpHeaderBytes(hdrBytes, maxBytes, &expectedBytes);
    if (err != AudioUploadError::Ok) return FileCheckResult::InvalidFormat;
    return (expectedBytes == sz) ? FileCheckResult::Valid : FileCheckResult::InvalidSize;
}

inline AudioSlotDiagnostics inspectAudioSlot(IAudioFS &fs, AudioSlotId slot, bool isUploading = false) {
    AudioSlotDiagnostics d{};
    d.slot = slot;
    const uint8_t idx = static_cast<uint8_t>(slot);
    if (slot == AudioSlotId::Invalid || idx >= static_cast<uint8_t>(AudioSlotId::Count)) {
        d.state = AudioSlotState::Unknown;
        return d;
    }

    const size_t maxB = audioSlotMaxBytes(slot);
    const char *offP = audioSlotOfficialPath(slot);
    const char *bakP = audioSlotBakPath(slot);
    const char *tmpP = audioSlotTmpPath(slot);

    AudioDeleteRecord delRec{};
    const FileCheckResult delSt = inspectAudioDeleteRecord(fs, slot, &delRec);
    const FileCheckResult offSt = inspectAdpHeaderQuick(fs, offP, maxB);
    const FileCheckResult bakEx = fs.probeExists(bakP);
    const FileCheckResult tmpEx = fs.probeExists(tmpP);

    d.officialStatus = offSt;
    d.deleteStatus = delSt;
    d.hasOfficial = (offSt != FileCheckResult::NotFound);
    d.hasBackup = (bakEx != FileCheckResult::NotFound);
    d.hasTemp = (tmpEx != FileCheckResult::NotFound);
    d.hasDeleteRecord = (delSt != FileCheckResult::NotFound);

    if (isUploading) {
        d.state = AudioSlotState::Uploading;
        d.playable = (offSt == FileCheckResult::Valid && delSt == FileCheckResult::NotFound);
        return d;
    }

    // Phase 0: Check .del tombstone first (B23 consistency!)
    if (delSt == FileCheckResult::Valid) {
        const bool anyUncertain = isTransientOrUncertainCheck(offSt) ||
                                  isTransientOrUncertainCheck(bakEx) ||
                                  isTransientOrUncertainCheck(tmpEx);
        if (anyUncertain) {
            d.state = AudioSlotState::Unknown;
            d.hadIoError = true;
            d.pendingCleanup = true;
            return d;
        }
        if (offSt != FileCheckResult::NotFound) {
            d.state = AudioSlotState::DeletePending;
            d.pendingCleanup = true;
            return d;
        }
        // Official .adp is gone; leftover .bak/.tmp/.del awaits cleanup
        d.state = AudioSlotState::CleanupPending;
        d.pendingCleanup = true;
        return d;
    }
    if (delSt != FileCheckResult::NotFound) {
        if (isTransientOrUncertainCheck(delSt)) {
            d.state = AudioSlotState::Unknown;
            d.hadIoError = true;
            d.pendingRecovery = true;
        } else {
            d.state = AudioSlotState::Corrupt;
            d.corrupt = true;
            d.pendingRecovery = true;
        }
        return d;
    }

    // Phase 1: No .del tombstone -> evaluate .adp / .bak / .tmp!
    if (isTransientOrUncertainCheck(offSt)) {
        d.state = AudioSlotState::Unknown;
        d.hadIoError = true;
        d.pendingRecovery = true;
        return d;
    }
    if (offSt == FileCheckResult::Valid) {
        d.playable = true;
        if (isTransientOrUncertainCheck(bakEx) || isTransientOrUncertainCheck(tmpEx)) {
            d.state = AudioSlotState::Ready;
            d.hadIoError = true;
            d.pendingCleanup = true;
        } else if (bakEx == FileCheckResult::Valid || tmpEx == FileCheckResult::Valid) {
            // Playable official audio exists, but stale .bak/.tmp remains awaiting cleanup
            d.state = AudioSlotState::Ready;
            d.pendingCleanup = true;
        } else {
            d.state = AudioSlotState::Ready;
        }
        return d;
    }

    // Official .adp is missing or definitively corrupt
    if (isTransientOrUncertainCheck(bakEx) || isTransientOrUncertainCheck(tmpEx)) {
        d.state = AudioSlotState::Unknown;
        d.hadIoError = true;
        d.pendingRecovery = true;
        return d;
    }
    if (bakEx == FileCheckResult::Valid) {
        const FileCheckResult bakSt = inspectAdpHeaderQuick(fs, bakP, maxB);
        if (bakSt == FileCheckResult::Valid) {
            d.state = AudioSlotState::RecoveryPending;
            d.pendingRecovery = true;
            return d;
        }
        if (isTransientOrUncertainCheck(bakSt)) {
            d.state = AudioSlotState::Unknown;
            d.hadIoError = true;
            d.pendingRecovery = true;
            return d;
        }
    }
    if (tmpEx == FileCheckResult::Valid) {
        const FileCheckResult tmpSt = inspectAdpHeaderQuick(fs, tmpP, maxB);
        if (tmpSt == FileCheckResult::Valid) {
            d.state = AudioSlotState::RecoveryPending;
            d.pendingRecovery = true;
            return d;
        }
        if (isTransientOrUncertainCheck(tmpSt)) {
            d.state = AudioSlotState::Unknown;
            d.hadIoError = true;
            d.pendingRecovery = true;
            return d;
        }
    }
    if (isDefinitiveCorruptionCheck(offSt) || bakEx == FileCheckResult::Valid || tmpEx == FileCheckResult::Valid) {
        d.state = AudioSlotState::Corrupt;
        d.corrupt = true;
        d.pendingRecovery = true;
        return d;
    }

    d.state = AudioSlotState::Empty;
    return d;
}

// B30: Live per-slot audio diagnostics tracker (zero per-frame FS scans, O(1) single-slot refresh).
class AudioDiagnosticsTracker {
public:
    static constexpr uint8_t SlotCount = static_cast<uint8_t>(AudioSlotId::Count);

    AudioDiagnosticsTracker() { reset(); }

    void reset() {
        for (uint8_t i = 0u; i < SlotCount; ++i) {
            slots_[i] = AudioSlotDiagnostics{};
            slots_[i].slot = static_cast<AudioSlotId>(i);
            slots_[i].state = AudioSlotState::Empty;
        }
        recomputeMasks();
    }

    // Refreshes ONLY one mutated audio slot (zero impact on other 4 slots, zero Flash writes).
    const AudioSlotDiagnostics &refreshSlot(IAudioFS &fs, AudioSlotId slot, bool isUploading = false) {
        const uint8_t idx = static_cast<uint8_t>(slot);
        if (slot == AudioSlotId::Invalid || idx >= SlotCount) return fallback_;
        slots_[idx] = inspectAudioSlot(fs, slot, isUploading);
        recomputeMasks();
        return slots_[idx];
    }

    // Refreshes all 5 slots (called at boot recovery, /storage_check, or remount).
    void refreshAll(IAudioFS &fs, AudioSlotId uploadingSlot = AudioSlotId::Invalid) {
        for (uint8_t i = 0u; i < SlotCount; ++i) {
            const auto sid = static_cast<AudioSlotId>(i);
            slots_[i] = inspectAudioSlot(fs, sid, sid == uploadingSlot);
        }
        recomputeMasks();
    }

    // Updates tracker from a recovery run (re-inspects slots cleanly & records cumulative recovery count).
    void noteRecoveryComplete(IAudioFS &fs, const AudioRecoveryReport &rep) {
        if (totalRecoveryRuns_ < 0xFFFFFFFFu) ++totalRecoveryRuns_;
        lastRecovery_ = rep;
        refreshAll(fs);
    }

    void noteUploadFailure() {
        if (totalUploadFailures_ < 0xFFFFFFFFu) ++totalUploadFailures_;
    }

    void noteDeleteFailure() {
        if (totalDeleteFailures_ < 0xFFFFFFFFu) ++totalDeleteFailures_;
    }

    const AudioSlotDiagnostics &slotInfo(AudioSlotId slot) const {
        const uint8_t idx = static_cast<uint8_t>(slot);
        return (slot != AudioSlotId::Invalid && idx < SlotCount) ? slots_[idx] : fallback_;
    }

    AudioSlotState slotState(AudioSlotId slot) const { return slotInfo(slot).state; }

    // Current live anomaly & status masks (reflect REAL filesystem state, NEVER stale historical faults!).
    uint8_t playableMask() const { return playableMask_; }
    uint8_t pendingRecoveryMask() const { return pendingRecoveryMask_; }
    uint8_t pendingCleanupMask() const { return pendingCleanupMask_; }
    uint8_t corruptMask() const { return corruptMask_; }
    uint8_t ioErrorMask() const { return ioErrorMask_; }
    bool hasAnyIoError() const { return ioErrorMask_ != 0u; }

    // Historical cumulative counters (explicitly separated from current active anomalies).
    uint32_t totalUploadFailures() const { return totalUploadFailures_; }
    uint32_t totalDeleteFailures() const { return totalDeleteFailures_; }
    uint32_t totalRecoveryRuns() const { return totalRecoveryRuns_; }
    const AudioRecoveryReport &lastRecoveryReport() const { return lastRecovery_; }

private:
    void recomputeMasks() {
        playableMask_ = 0u;
        pendingRecoveryMask_ = 0u;
        pendingCleanupMask_ = 0u;
        corruptMask_ = 0u;
        ioErrorMask_ = 0u;
        for (uint8_t i = 0u; i < SlotCount; ++i) {
            const uint8_t bit = static_cast<uint8_t>(1u << i);
            if (slots_[i].playable)        playableMask_ |= bit;
            if (slots_[i].pendingRecovery) pendingRecoveryMask_ |= bit;
            if (slots_[i].pendingCleanup)  pendingCleanupMask_ |= bit;
            if (slots_[i].corrupt)         corruptMask_ |= bit;
            if (slots_[i].hadIoError)      ioErrorMask_ |= bit;
        }
    }

    AudioSlotDiagnostics slots_[SlotCount]{};
    AudioSlotDiagnostics fallback_{};
    AudioRecoveryReport lastRecovery_{};
    uint8_t playableMask_ = 0u;
    uint8_t pendingRecoveryMask_ = 0u;
    uint8_t pendingCleanupMask_ = 0u;
    uint8_t corruptMask_ = 0u;
    uint8_t ioErrorMask_ = 0u;
    uint32_t totalUploadFailures_ = 0u;
    uint32_t totalDeleteFailures_ = 0u;
    uint32_t totalRecoveryRuns_ = 0u;
};

} // namespace aquarium
