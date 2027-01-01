#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "storage_fault_plan.h"
#include "../../src/audio_upload_session.h"

namespace aquarium_test {

// Shared Fault-Injection Audio FS implementing ALL Section 9.1 fault types:
// - Nth openWrite / openRead / exists / stat / write / close / read / rename / remove failures
// - Immediate persistence on every write() (non-atomic FAT behavior: truncated/partial writes stay on disk!)
// - Silent mid-stream byte corruption on write (tests CRC/header detection!)
// - "Rename/remove/close actually happened on disk, yet returned false!"
// - Single & persistent readback failures
// - Strict readOnly mode with full MutationCounters (tests B17 0-write invariant!)
// - Sudden FS unavailability, handle-leak detection (`hasOpenHandles()`), and clean reboot disk snapshots!
class FaultyAudioFS : public aquarium::IAudioFS {
public:
    std::map<std::string, std::vector<uint8_t>> files;
    MutationCounters mutations{};
    size_t capacityBytes = 4u * 1024u * 1024u;

    // Backwards-compatible V43.9 fields (preserved for build/v439_review.cpp & audio_upload_test.cpp)
    int failOpenWriteAt = 0;
    int failWriteAt = 0;
    bool partialNextWrite = false;
    int failCloseWriteAt = 0;
    int failReadAt = 0;
    int failRenameAt = 0;
    bool failRemove = false;

    // V43.9.1 expanded Section 9.1 fault knobs
    bool readOnlyMode = false;
    bool unavailable = false;
    bool persistentReadFail = false;
    int failReadRemaining = 0;
    int failOpenReadAt = 0;
    int failExistsAt = 0;
    int failStatAt = 0;
    int failRemoveAt = 0;
    int renameHappensButFalseAt = 0;
    int removeHappensButFalseAt = 0;
    int closePersistsButFalseAt = 0;
    int corruptWrittenByteAt = 0; // Flips 1 byte in written buffer while returning full len
    std::string readFailPathSubstr;

    std::string curWrPath;
    std::vector<uint8_t> curWrBuf;
    bool wrOpen = false;

    std::string curRdPath;
    size_t curRdPos = 0;
    bool rdOpen = false;

    void clearFaults() {
        failOpenWriteAt = 0;
        failWriteAt = 0;
        partialNextWrite = false;
        failCloseWriteAt = 0;
        failReadAt = 0;
        failRenameAt = 0;
        failRemove = false;
        readOnlyMode = false;
        unavailable = false;
        persistentReadFail = false;
        failReadRemaining = 0;
        failOpenReadAt = 0;
        failExistsAt = 0;
        failStatAt = 0;
        failRemoveAt = 0;
        renameHappensButFalseAt = 0;
        removeHappensButFalseAt = 0;
        closePersistsButFalseAt = 0;
        corruptWrittenByteAt = 0;
        readFailPathSubstr.clear();
    }

    bool hasOpenHandles() const { return wrOpen || rdOpen; }

    FaultyAudioFS snapshotForReboot() const {
        FaultyAudioFS next;
        next.files = files;
        next.capacityBytes = capacityBytes;
        return next;
    }

    size_t usedTotal() const {
        size_t s = 0;
        for (const auto &kv : files) s += kv.second.size();
        return s;
    }

    bool pathMatchesReadFilter(const char *path) const {
        if (readFailPathSubstr.empty()) return true;
        return path && std::string(path).find(readFailPathSubstr) != std::string::npos;
    }

    bool isReadOnly() const override { return readOnlyMode; }

    aquarium::FileCheckResult probeExists(const char *path) override {
        if (unavailable || !path) return aquarium::FileCheckResult::IoError;
        if (hitCountdown(failExistsAt)) return aquarium::FileCheckResult::IoError;
        return files.count(path) > 0 ? aquarium::FileCheckResult::Valid : aquarium::FileCheckResult::NotFound;
    }

    aquarium::FileCheckResult statFile(const char *path, size_t &outSize) override {
        outSize = 0u;
        if (unavailable || !path) return aquarium::FileCheckResult::IoError;
        if (hitCountdown(failStatAt)) return aquarium::FileCheckResult::IoError;
        auto it = files.find(path);
        if (it == files.end()) return aquarium::FileCheckResult::NotFound;
        outSize = it->second.size();
        return aquarium::FileCheckResult::Valid;
    }

    bool exists(const char *path) override {
        return probeExists(path) == aquarium::FileCheckResult::Valid;
    }

    bool fileSize(const char *path, size_t &outSize) override {
        return statFile(path, outSize) == aquarium::FileCheckResult::Valid;
    }

    size_t freeBytes() const override {
        if (unavailable) return 0u;
        const size_t u = usedTotal();
        return capacityBytes > u ? (capacityBytes - u) : 0u;
    }

    bool openWrite(const char *path) override {
        if (!path) return false;
        ++mutations.writeCount;
        if (readOnlyMode || unavailable) return false;
        if (hitCountdown(failOpenWriteAt)) return false;
        curWrPath = path;
        curWrBuf.clear();
        wrOpen = true;
        if (files.count(curWrPath) > 0) ++mutations.truncateCount;
        files[curWrPath].clear(); // Immediately truncates on disk like real FAT FILE_WRITE!
        return true;
    }

    size_t write(const uint8_t *data, size_t len) override {
        if (!wrOpen || !data || len == 0u) return 0u;
        ++mutations.writeCount;
        if (readOnlyMode || unavailable) return 0u;
        if (hitCountdown(failWriteAt)) {
            if (partialNextWrite && len > 1u) {
                partialNextWrite = false;
                const size_t half = len / 2u;
                curWrBuf.insert(curWrBuf.end(), data, data + half);
                files[curWrPath] = curWrBuf; // Partial write immediately persisted on disk!
                return half;
            }
            return 0u;
        }
        if (usedTotal() - files[curWrPath].size() + curWrBuf.size() + len > capacityBytes) return 0u;
        curWrBuf.insert(curWrBuf.end(), data, data + len);
        if (hitCountdown(corruptWrittenByteAt) && !curWrBuf.empty()) {
            curWrBuf[curWrBuf.size() - 1u] ^= 0x5Au;
        }
        files[curWrPath] = curWrBuf;
        return len;
    }

    bool closeWrite() override {
        if (!wrOpen) return true;
        wrOpen = false;
        if (readOnlyMode || unavailable) return false;
        if (hitCountdown(closePersistsButFalseAt)) {
            files[curWrPath] = curWrBuf; // Persisted yet close returns false!
            return false;
        }
        if (hitCountdown(failCloseWriteAt)) return false;
        files[curWrPath] = curWrBuf;
        return true;
    }

    aquarium::FileCheckResult openReadChecked(const char *path) override {
        if (unavailable || !path) return aquarium::FileCheckResult::IoError;
        if (pathMatchesReadFilter(path)) {
            if (persistentReadFail) return aquarium::FileCheckResult::IoError;
            if (hitCountdown(failOpenReadAt)) return aquarium::FileCheckResult::IoError;
        }
        if (files.count(path) == 0) return aquarium::FileCheckResult::NotFound;
        curRdPath = path;
        curRdPos = 0;
        rdOpen = true;
        return aquarium::FileCheckResult::Valid;
    }

    bool openRead(const char *path) override {
        return openReadChecked(path) == aquarium::FileCheckResult::Valid;
    }

    aquarium::FileCheckResult readChecked(uint8_t *dst, size_t len, size_t &outRead) override {
        outRead = 0u;
        if (!rdOpen || !dst || unavailable) return aquarium::FileCheckResult::IoError;
        if (pathMatchesReadFilter(curRdPath.c_str())) {
            if (persistentReadFail) return aquarium::FileCheckResult::IoError;
            if (failReadRemaining > 0) {
                --failReadRemaining;
                return aquarium::FileCheckResult::IoError;
            }
            if (hitCountdown(failReadAt)) return aquarium::FileCheckResult::IoError;
        }
        auto it = files.find(curRdPath);
        if (it == files.end()) return aquarium::FileCheckResult::IoError;
        const auto &v = it->second;
        if (curRdPos >= v.size()) return aquarium::FileCheckResult::Valid;
        const size_t n = std::min<size_t>(len, v.size() - curRdPos);
        std::memcpy(dst, v.data() + curRdPos, n);
        curRdPos += n;
        outRead = n;
        return aquarium::FileCheckResult::Valid;
    }

    size_t read(uint8_t *dst, size_t len) override {
        size_t got = 0u;
        return readChecked(dst, len, got) == aquarium::FileCheckResult::Valid ? got : 0u;
    }

    void closeRead() override { rdOpen = false; }

    bool rename(const char *from, const char *to) override {
        if (!from || !to) return false;
        ++mutations.renameCount;
        if (readOnlyMode || unavailable) return false;
        if (hitCountdown(failRenameAt)) return false;
        auto it = files.find(from);
        if (it == files.end()) return false;
        files[to] = std::move(it->second);
        files.erase(it);
        if (hitCountdown(renameHappensButFalseAt)) {
            return false; // Rename ALREADY occurred on disk, yet API returns false!
        }
        return true;
    }

    bool remove(const char *path) override {
        if (!path) return false;
        ++mutations.removeCount;
        if (readOnlyMode || unavailable || failRemove) return false;
        if (hitCountdown(failRemoveAt)) return false;
        if (hitCountdown(removeHappensButFalseAt)) {
            files.erase(path); // Remove ALREADY occurred on disk, yet API returns false!
            return false;
        }
        return files.erase(path) > 0;
    }
};

} // namespace aquarium_test
