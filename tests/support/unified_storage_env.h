#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "storage_fault_plan.h"
#include "../../src/storage_manager.h"
#include "../../src/gallery_index.h"
#include "../../src/audio_upload_session.h"
#include "../../src/concurrency_guard.h"

namespace aquarium_test {

// v43.9.2 (Section 8.7 & 10.2): Unified shared backing store so StorageManager, GalleryIndexManager,
// and AudioUploadSession observe the EXACT SAME real-time file map, free space, mount state, and read-only guard!
struct UnifiedDiskState {
    std::map<std::string, std::vector<uint8_t>> files;
    std::set<std::string> dirs;
    size_t capacityBytes = 9u * 1024u * 1024u;
    size_t baseOverheadBytes = 0u; // Allows dialing exact free space (0 KB .. 512 KB) accurately!
    bool mounted = false;
    bool readOnlyBackend = false;
    bool mountFails = false;
    bool failProbeWrite = false;
    int mountNoFormatCalls = 0;
    int mountWithFormatCalls = 0;
    int unmountCalls = 0;
    MutationCounters mutations{};

    size_t usedTotal() const {
        size_t s = baseOverheadBytes;
        for (const auto &kv : files) s += kv.second.size();
        return s;
    }

    size_t freeTotal() const {
        if (!mounted) return 0u;
        const size_t u = usedTotal();
        return capacityBytes > u ? (capacityBytes - u) : 0u;
    }

    // Configures baseOverheadBytes so freeTotal() equals exact `targetFreeBytes` right now!
    void setExactFreeBytes(size_t targetFreeBytes) {
        size_t filesSz = 0u;
        for (const auto &kv : files) filesSz += kv.second.size();
        capacityBytes = std::max<size_t>(filesSz + targetFreeBytes + 65536u, 4u * 1024u * 1024u);
        baseOverheadBytes = capacityBytes - filesSz - targetFreeBytes;
    }
};

class UnifiedStorageBackend : public aquarium::IStorageBackend {
public:
    explicit UnifiedStorageBackend(UnifiedDiskState &d) : disk(d) {}

    bool mount(bool formatOnFail) override {
        if (formatOnFail) {
            ++disk.mountWithFormatCalls;
            disk.files.clear();
            disk.dirs.clear();
            disk.baseOverheadBytes = 0u;
            disk.mountFails = false;
            disk.mounted = true;
            return true;
        }
        ++disk.mountNoFormatCalls;
        if (disk.mountFails) {
            disk.mounted = false;
            return false;
        }
        disk.mounted = true;
        return true;
    }
    void unmount() override {
        ++disk.unmountCalls;
        disk.mounted = false;
    }
    bool exists(const char *path) override {
        if (!disk.mounted || !path) return false;
        return disk.dirs.count(path) > 0 || disk.files.count(path) > 0;
    }
    bool mkdir(const char *path) override {
        if (!disk.mounted || !path) return false;
        ++disk.mutations.mkdirCount;
        if (disk.readOnlyBackend) return false;
        disk.dirs.insert(path);
        return true;
    }
    bool remove(const char *path) override {
        if (!disk.mounted || !path) return false;
        ++disk.mutations.removeCount;
        if (disk.readOnlyBackend) return false;
        return disk.files.erase(path) > 0 || disk.dirs.erase(path) > 0;
    }
    bool probeWritable(const char *probePath) override {
        (void)probePath;
        if (!disk.mounted || disk.readOnlyBackend || disk.failProbeWrite) return false;
        return disk.freeTotal() > 0u;
    }
    bool isReadOnlyBackend() const override { return disk.readOnlyBackend; }
    size_t totalBytes() const override { return disk.mounted ? disk.capacityBytes : 0u; }
    size_t usedBytes() const override { return disk.mounted ? disk.usedTotal() : 0u; }
    size_t freeBytes() const override { return disk.freeTotal(); }

private:
    UnifiedDiskState &disk;
};

class UnifiedGalleryFS : public aquarium::IGalleryFS {
public:
    explicit UnifiedGalleryFS(UnifiedDiskState &d, const aquarium::StorageManager *sm = nullptr)
        : disk(d), guard(sm) {}

    void bindStorageGuard(const aquarium::StorageManager *sm) { guard = sm; }

    int failWriteCountdown = 0;
    int failReadCountdown = 0;
    int failRemoveCountdown = 0;
    bool failRemove = false;
    bool persistentReadFail = false;
    std::string readFailPathSubstr;

    void clearFaults() {
        failWriteCountdown = 0;
        failReadCountdown = 0;
        failRemoveCountdown = 0;
        failRemove = false;
        persistentReadFail = false;
        readFailPathSubstr.clear();
    }

    bool isReadOnly() const override {
        if (disk.readOnlyBackend || !disk.mounted) return true;
        if (guard) {
            const auto st = guard->currentState();
            return !guard->isMounted() || st == aquarium::StorageState::ReadOnly ||
                   st == aquarium::StorageState::RecoveryRequired || st == aquarium::StorageState::MountFailed ||
                   st == aquarium::StorageState::Uninitialized;
        }
        return false;
    }

    aquarium::FileCheckResult probeExists(const char *path) override {
        if (!disk.mounted || !path) return aquarium::FileCheckResult::IoError;
        return disk.files.count(path) > 0 ? aquarium::FileCheckResult::Valid : aquarium::FileCheckResult::NotFound;
    }
    aquarium::FileCheckResult statFile(const char *path, size_t &outSize) override {
        outSize = 0u;
        if (!disk.mounted || !path) return aquarium::FileCheckResult::IoError;
        auto it = disk.files.find(path);
        if (it == disk.files.end()) return aquarium::FileCheckResult::NotFound;
        outSize = it->second.size();
        return aquarium::FileCheckResult::Valid;
    }
    bool exists(const char *path) override { return probeExists(path) == aquarium::FileCheckResult::Valid; }
    bool fileSize(const char *path, size_t &outSize) override { return statFile(path, outSize) == aquarium::FileCheckResult::Valid; }
    size_t freeBytes() const override { return disk.freeTotal(); }

    bool writeAll(const char *path, const uint8_t *data, size_t len) override {
        if (!path || !data) return false;
        ++disk.mutations.writeCount;
        if (isReadOnly() || hitCountdown(failWriteCountdown)) return false;
        const size_t existing = disk.files.count(path) ? disk.files[path].size() : 0u;
        if (disk.usedTotal() - existing + len > disk.capacityBytes) return false;
        disk.files[path].assign(data, data + len);
        return true;
    }

    aquarium::FileCheckResult readExactChecked(const char *path, uint8_t *dst, size_t len) override {
        if (!disk.mounted || !path || !dst) return aquarium::FileCheckResult::IoError;
        const bool match = readFailPathSubstr.empty() || std::string(path).find(readFailPathSubstr) != std::string::npos;
        if (match && (persistentReadFail || hitCountdown(failReadCountdown))) return aquarium::FileCheckResult::IoError;
        auto it = disk.files.find(path);
        if (it == disk.files.end()) return aquarium::FileCheckResult::NotFound;
        if (it->second.size() != len) return aquarium::FileCheckResult::InvalidSize;
        std::memcpy(dst, it->second.data(), len);
        return aquarium::FileCheckResult::Valid;
    }
    bool readExact(const char *path, uint8_t *dst, size_t len) override {
        return readExactChecked(path, dst, len) == aquarium::FileCheckResult::Valid;
    }
    aquarium::FileCheckResult readUpToChecked(const char *path, uint8_t *dst, size_t maxLen, size_t &outRead) override {
        outRead = 0u;
        if (!disk.mounted || !path || !dst) return aquarium::FileCheckResult::IoError;
        auto it = disk.files.find(path);
        if (it == disk.files.end()) return aquarium::FileCheckResult::NotFound;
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
        if (!disk.mounted || !path) return aquarium::FileCheckResult::IoError;
        auto it = disk.files.find(path);
        if (it == disk.files.end()) return aquarium::FileCheckResult::NotFound;
        if (it->second.size() != expectedLen) return aquarium::FileCheckResult::InvalidSize;
        uint32_t crc = 0u;
        constexpr size_t Chunk = 8192u;
        for (size_t off = 0u; off < expectedLen; off += Chunk) {
            const size_t n = std::min<size_t>(Chunk, expectedLen - off);
            crc = aquarium::galleryCrc32Update(crc, it->second.data() + off, n);
            if (yieldCb) yieldCb();
        }
        outCrc = crc;
        return aquarium::FileCheckResult::Valid;
    }
    bool remove(const char *path) override {
        if (!path) return false;
        ++disk.mutations.removeCount;
        if (isReadOnly() || failRemove || hitCountdown(failRemoveCountdown)) return false;
        return disk.files.erase(path) > 0;
    }

private:
    UnifiedDiskState &disk;
    const aquarium::StorageManager *guard;
};

class UnifiedAudioFS : public aquarium::IAudioFS {
public:
    explicit UnifiedAudioFS(UnifiedDiskState &d, const aquarium::StorageManager *sm = nullptr)
        : disk(d), guard(sm) {}

    void bindStorageGuard(const aquarium::StorageManager *sm) { guard = sm; }

    int failOpenWriteAt = 0;
    int failWriteAt = 0;
    int failCloseWriteAt = 0;
    int failRenameAt = 0;
    int failRemoveAt = 0;
    bool failRemove = false;

    void clearFaults() {
        failOpenWriteAt = 0;
        failWriteAt = 0;
        failCloseWriteAt = 0;
        failRenameAt = 0;
        failRemoveAt = 0;
        failRemove = false;
    }

    bool isReadOnly() const override {
        if (disk.readOnlyBackend || !disk.mounted) return true;
        if (guard) {
            const auto st = guard->currentState();
            return !guard->isMounted() || st == aquarium::StorageState::ReadOnly ||
                   st == aquarium::StorageState::RecoveryRequired || st == aquarium::StorageState::MountFailed ||
                   st == aquarium::StorageState::Uninitialized;
        }
        return false;
    }
    aquarium::FileCheckResult probeExists(const char *path) override {
        if (!disk.mounted || !path) return aquarium::FileCheckResult::IoError;
        return disk.files.count(path) > 0 ? aquarium::FileCheckResult::Valid : aquarium::FileCheckResult::NotFound;
    }
    aquarium::FileCheckResult statFile(const char *path, size_t &outSize) override {
        outSize = 0u;
        if (!disk.mounted || !path) return aquarium::FileCheckResult::IoError;
        auto it = disk.files.find(path);
        if (it == disk.files.end()) return aquarium::FileCheckResult::NotFound;
        outSize = it->second.size();
        return aquarium::FileCheckResult::Valid;
    }
    bool exists(const char *path) override { return probeExists(path) == aquarium::FileCheckResult::Valid; }
    bool fileSize(const char *path, size_t &outSize) override { return statFile(path, outSize) == aquarium::FileCheckResult::Valid; }
    size_t freeBytes() const override { return disk.freeTotal(); }

    bool openWrite(const char *path) override {
        if (!path) return false;
        ++disk.mutations.writeCount;
        if (isReadOnly() || hitCountdown(failOpenWriteAt)) return false;
        curWrPath = path;
        curWrBuf.clear();
        wrOpen = true;
        disk.files[curWrPath].clear();
        return true;
    }
    size_t write(const uint8_t *data, size_t len) override {
        if (!wrOpen || !data || len == 0u) return 0u;
        ++disk.mutations.writeCount;
        if (isReadOnly() || hitCountdown(failWriteAt)) return 0u;
        if (disk.usedTotal() - disk.files[curWrPath].size() + curWrBuf.size() + len > disk.capacityBytes) return 0u;
        curWrBuf.insert(curWrBuf.end(), data, data + len);
        disk.files[curWrPath] = curWrBuf;
        return len;
    }
    bool closeWrite() override {
        if (!wrOpen) return true;
        wrOpen = false;
        if (isReadOnly() || hitCountdown(failCloseWriteAt)) return false;
        disk.files[curWrPath] = curWrBuf;
        return true;
    }
    aquarium::FileCheckResult openReadChecked(const char *path) override {
        if (!disk.mounted || !path) return aquarium::FileCheckResult::IoError;
        if (disk.files.count(path) == 0) return aquarium::FileCheckResult::NotFound;
        curRdPath = path;
        curRdPos = 0u;
        rdOpen = true;
        return aquarium::FileCheckResult::Valid;
    }
    bool openRead(const char *path) override { return openReadChecked(path) == aquarium::FileCheckResult::Valid; }
    aquarium::FileCheckResult readChecked(uint8_t *dst, size_t len, size_t &outRead) override {
        outRead = 0u;
        if (!rdOpen || !dst || !disk.mounted) return aquarium::FileCheckResult::IoError;
        auto it = disk.files.find(curRdPath);
        if (it == disk.files.end()) return aquarium::FileCheckResult::IoError;
        if (curRdPos >= it->second.size()) return aquarium::FileCheckResult::Valid;
        const size_t n = std::min<size_t>(len, it->second.size() - curRdPos);
        std::memcpy(dst, it->second.data() + curRdPos, n);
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
        ++disk.mutations.renameCount;
        if (isReadOnly() || hitCountdown(failRenameAt)) return false;
        auto it = disk.files.find(from);
        if (it == disk.files.end()) return false;
        disk.files[to] = std::move(it->second);
        disk.files.erase(it);
        return true;
    }
    bool remove(const char *path) override {
        if (!path) return false;
        ++disk.mutations.removeCount;
        if (isReadOnly() || failRemove || hitCountdown(failRemoveAt)) return false;
        return disk.files.erase(path) > 0;
    }

private:
    UnifiedDiskState &disk;
    const aquarium::StorageManager *guard;
    std::string curWrPath;
    std::vector<uint8_t> curWrBuf;
    bool wrOpen = false;
    std::string curRdPath;
    size_t curRdPos = 0u;
    bool rdOpen = false;
};

struct UnifiedStorageEnv {
    UnifiedDiskState disk;
    UnifiedStorageBackend backend{disk};
    aquarium::StorageManager sm;
    UnifiedGalleryFS galleryFs{disk, &sm};
    UnifiedAudioFS audioFs{disk, &sm};
    aquarium::GalleryIndexManager gallery;
    aquarium::StorageMaintenanceCoordinator coord;

    bool coldBoot() {
        disk.mounted = false;
        const bool smOk = sm.begin(backend);
        if (sm.canRead()) {
            const auto mode = sm.recommendedRecoveryMode();
            (void)aquarium::recoverAllAudioSlots(audioFs, mode);
            (void)gallery.loadAndRecover(galleryFs, mode);
        } else {
            gallery.resetMemory();
        }
        return smOk;
    }
};

} // namespace aquarium_test
