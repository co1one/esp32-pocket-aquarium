#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "storage_fault_plan.h"
#include "../../src/gallery_index.h"

namespace aquarium_test {

// Shared Fault-Injection Gallery FS implementing ALL Section 9.1 fault types:
// - Nth exists / stat / read / write / remove / stream-CRC failures
// - Truncated / partial writes persisted to disk BEFORE returning false
// - Silent mid-file byte corruption on write (returns true + full size; tests B15!)
// - "Operation actually happened on disk, yet API returned false" (write & remove!)
// - Single & persistent readback failures (tests B14 Indeterminate vs transient retry!)
// - Strict readOnly mode with full MutationCounters (tests B17 0-write invariant!)
// - Sudden FS unavailability & clean reboot disk snapshots!
class FaultyGalleryFS : public aquarium::IGalleryFS {
public:
    std::map<std::string, std::vector<uint8_t>> files;
    std::map<std::string, uint32_t> writeCounts;
    MutationCounters mutations{};
    size_t capacityBytes = 8u * 1024u * 1024u;

    // Backwards-compatible V43.9 fields (preserved for build/v439_review.cpp & gallery_test.cpp)
    int failWriteCountdown = 0;
    bool truncateNextWrite = false;
    int failReadCountdown = 0;
    bool failRemove = false;
    bool matchPathFilterOnly = false;
    std::string failPathSubstr;

    // V43.9.1 expanded Section 9.1 fault knobs
    bool readOnlyMode = false;
    bool unavailable = false;
    bool persistentReadFail = false;
    int failReadRemaining = 0;         // Fails the next N readExactChecked / computeFileCrc32Stream calls!
    int failExistsCountdown = 0;
    int failStatCountdown = 0;
    int failStreamCrcCountdown = 0;
    int failRemoveCountdown = 0;
    int corruptWriteByteCountdown = 0; // Writes full size & returns true, but flips 1 middle byte (B15!)
    int writePersistsButFalseCountdown = 0;  // Persists FULL data on disk, yet returns false!
    int removeHappensButFalseCountdown = 0;  // Deletes file on disk, yet returns false!
    int shortReadCountdown = 0;
    std::string readFailPathSubstr;    // Optional path filter for persistentReadFail / failReadRemaining

    void clearFaults() {
        failWriteCountdown = 0;
        truncateNextWrite = false;
        failReadCountdown = 0;
        failRemove = false;
        matchPathFilterOnly = false;
        failPathSubstr.clear();
        readOnlyMode = false;
        unavailable = false;
        persistentReadFail = false;
        failReadRemaining = 0;
        failExistsCountdown = 0;
        failStatCountdown = 0;
        failStreamCrcCountdown = 0;
        failRemoveCountdown = 0;
        corruptWriteByteCountdown = 0;
        writePersistsButFalseCountdown = 0;
        removeHappensButFalseCountdown = 0;
        shortReadCountdown = 0;
        readFailPathSubstr.clear();
    }

    // Simulates a clean device reboot keeping ONLY persisted files & capacity (zero transient faults).
    FaultyGalleryFS snapshotForReboot() const {
        FaultyGalleryFS next;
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
        if (hitCountdown(failExistsCountdown)) return aquarium::FileCheckResult::IoError;
        return files.count(path) > 0 ? aquarium::FileCheckResult::Valid : aquarium::FileCheckResult::NotFound;
    }

    aquarium::FileCheckResult statFile(const char *path, size_t &outSize) override {
        outSize = 0u;
        if (unavailable || !path) return aquarium::FileCheckResult::IoError;
        if (hitCountdown(failStatCountdown)) return aquarium::FileCheckResult::IoError;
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

    bool writeAll(const char *path, const uint8_t *data, size_t len) override {
        if (!path || !data) return false;
        ++mutations.writeCount;
        if (readOnlyMode || unavailable) return false;

        if (matchPathFilterOnly && std::string(path).find(failPathSubstr) != std::string::npos) {
            if (hitCountdown(failWriteCountdown)) {
                if (truncateNextWrite) {
                    truncateNextWrite = false;
                    ++mutations.truncateCount;
                    files[path].assign(data, data + len / 2u);
                }
                return false;
            }
        } else if (!matchPathFilterOnly && hitCountdown(failWriteCountdown)) {
            if (truncateNextWrite) {
                truncateNextWrite = false;
                ++mutations.truncateCount;
                files[path].assign(data, data + len / 2u);
            }
            return false;
        }

        const size_t existing = files.count(path) ? files[path].size() : 0u;
        if (usedTotal() - existing + len > capacityBytes) return false;

        files[path].assign(data, data + len);
        ++writeCounts[path];

        // B15 silent media corruption: full length written & returns true, yet 1 middle byte flipped!
        if (hitCountdown(corruptWriteByteCountdown) && len > 0u) {
            files[path][len / 2u] ^= 0x3Cu;
            return true;
        }
        // Section 9.1: Data actually persisted to disk, yet API returns false!
        if (hitCountdown(writePersistsButFalseCountdown)) {
            return false;
        }
        return true;
    }

    aquarium::FileCheckResult readExactChecked(const char *path, uint8_t *dst, size_t len) override {
        if (unavailable || !path || !dst) return aquarium::FileCheckResult::IoError;
        if (pathMatchesReadFilter(path)) {
            if (persistentReadFail) return aquarium::FileCheckResult::IoError;
            if (failReadRemaining > 0) {
                --failReadRemaining;
                return aquarium::FileCheckResult::IoError;
            }
            if (hitCountdown(failReadCountdown)) return aquarium::FileCheckResult::IoError;
            if (hitCountdown(shortReadCountdown)) return aquarium::FileCheckResult::ShortRead;
        }
        auto it = files.find(path);
        if (it == files.end()) return aquarium::FileCheckResult::NotFound;
        if (it->second.size() != len) return aquarium::FileCheckResult::InvalidSize;
        std::memcpy(dst, it->second.data(), len);
        return aquarium::FileCheckResult::Valid;
    }

    bool readExact(const char *path, uint8_t *dst, size_t len) override {
        return readExactChecked(path, dst, len) == aquarium::FileCheckResult::Valid;
    }

    aquarium::FileCheckResult readUpToChecked(const char *path, uint8_t *dst, size_t maxLen, size_t &outRead) override {
        outRead = 0u;
        if (unavailable || !path || !dst) return aquarium::FileCheckResult::IoError;
        if (pathMatchesReadFilter(path)) {
            if (persistentReadFail) return aquarium::FileCheckResult::IoError;
            if (failReadRemaining > 0) {
                --failReadRemaining;
                return aquarium::FileCheckResult::IoError;
            }
            if (hitCountdown(failReadCountdown)) return aquarium::FileCheckResult::IoError;
        }
        auto it = files.find(path);
        if (it == files.end()) return aquarium::FileCheckResult::NotFound;
        const size_t n = std::min<size_t>(maxLen, it->second.size());
        std::memcpy(dst, it->second.data(), n);
        outRead = n;
        return aquarium::FileCheckResult::Valid;
    }

    size_t readUpTo(const char *path, uint8_t *dst, size_t maxLen) override {
        size_t n = 0u;
        return readUpToChecked(path, dst, maxLen, n) == aquarium::FileCheckResult::Valid ? n : 0u;
    }

    aquarium::FileCheckResult computeFileCrc32Stream(const char *path, size_t expectedLen,
                                                     uint32_t &outCrc, void (*yieldCb)() = nullptr) override {
        outCrc = 0u;
        if (unavailable || !path) return aquarium::FileCheckResult::IoError;
        if (hitCountdown(failStreamCrcCountdown)) return aquarium::FileCheckResult::IoError;
        if (pathMatchesReadFilter(path)) {
            if (persistentReadFail) return aquarium::FileCheckResult::IoError;
            if (failReadRemaining > 0) {
                --failReadRemaining;
                return aquarium::FileCheckResult::IoError;
            }
            if (hitCountdown(shortReadCountdown)) return aquarium::FileCheckResult::ShortRead;
        }
        auto it = files.find(path);
        if (it == files.end()) return aquarium::FileCheckResult::NotFound;
        if (it->second.size() != expectedLen) return aquarium::FileCheckResult::InvalidSize;
        // Stream in 8 KB blocks matching production FfatGalleryFS behavior!
        uint32_t crc = 0u;
        constexpr size_t Chunk = 8192u;
        size_t off = 0u;
        while (off < expectedLen) {
            const size_t n = std::min<size_t>(Chunk, expectedLen - off);
            crc = aquarium::galleryCrc32Update(crc, it->second.data() + off, n);
            off += n;
            if (yieldCb) yieldCb();
        }
        outCrc = crc;
        return aquarium::FileCheckResult::Valid;
    }

    bool remove(const char *path) override {
        if (!path) return false;
        ++mutations.removeCount;
        if (readOnlyMode || unavailable || failRemove) return false;
        if (hitCountdown(failRemoveCountdown)) return false;
        if (hitCountdown(removeHappensButFalseCountdown)) {
            files.erase(path); // Happened on disk, yet returns false!
            return false;
        }
        return files.erase(path) > 0;
    }

    uint32_t rawFileWriteTotal() const {
        uint32_t sum = 0;
        for (const auto &kv : writeCounts) {
            if (kv.first.find(".raw") != std::string::npos) sum += kv.second;
        }
        return sum;
    }
};

} // namespace aquarium_test
