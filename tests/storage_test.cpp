#include <cassert>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>
#include "../src/storage_manager.h"
#include "../src/audio_store.h"

using namespace aquarium;

namespace {

class FaultyStorageBackend : public IStorageBackend {
public:
    size_t totalCap = 9u * 1024u * 1024u;
    size_t usedCap  = 512u * 1024u;
    int failMountsRemaining = 0;
    bool persistentMountFail = false;
    bool failFormatMount = false;
    bool failMkdir = false;
    bool failProbeWrite = false;
    bool readOnlyBackend = false;
    bool provenBlankPartition = false;
    int blankCheckCalls = 0;
    int mountNoFormatCalls = 0;
    int mountWithFormatCalls = 0;
    int unmountCalls = 0;
    uint32_t totalRetryDelayMs = 0;
    std::set<std::string> dirs;
    std::set<std::string> userFiles;

    bool mount(bool formatOnFail) override {
        if (formatOnFail) {
            ++mountWithFormatCalls;
            if (failFormatMount) return false;
            // Formatting wipes user files on disk!
            userFiles.clear();
            dirs.clear();
            usedCap = 16u * 1024u;
            persistentMountFail = false;
            failMountsRemaining = 0;
            return true;
        }
        ++mountNoFormatCalls;
        // Model ESP-IDF wl_mount() side effect: calling mount(false) on a blank flash writes
        // Wear-Levelling metadata sectors to the tail, so a post-mount blank scan sees non-0xFF!
        provenBlankPartition = false;
        if (persistentMountFail) return false;
        if (failMountsRemaining > 0) {
            --failMountsRemaining;
            return false;
        }
        return true;
    }

    void unmount() override { ++unmountCalls; }
    bool exists(const char *path) override {
        if (!path) return false;
        return dirs.count(path) > 0 || userFiles.count(path) > 0;
    }
    bool mkdir(const char *path) override {
        if (failMkdir || !path) return false;
        dirs.insert(path);
        return true;
    }
    bool remove(const char *path) override {
        if (!path) return false;
        return userFiles.erase(path) > 0 || dirs.erase(path) > 0;
    }
    bool probeWritable(const char *probePath) override {
        (void)probePath;
        return !failProbeWrite;
    }
    bool isReadOnlyBackend() const override { return readOnlyBackend; }
    bool isPartitionProvenBlank() override {
        ++blankCheckCalls;
        return provenBlankPartition;
    }
    size_t totalBytes() const override { return totalCap; }
    size_t usedBytes() const override { return usedCap; }
    void delayBeforeRetry(uint32_t ms) override { totalRetryDelayMs += ms; }
};

void testNormalMount() {
    FaultyStorageBackend be;
    be.userFiles.insert("/polaroids/s0.raw");
    be.userFiles.insert("/audio/custom_bgm.adp");
    StorageManager sm;
    assert(sm.currentState() == StorageState::Uninitialized);
    assert(sm.begin(be));
    assert(sm.currentState() == StorageState::Ready);
    assert(sm.isMounted() && sm.isReadable() && sm.isWritable());
    assert(be.mountWithFormatCalls == 0);
    assert(be.mountNoFormatCalls == 1);
    assert(be.dirs.count("/polaroids") == 1 && be.dirs.count("/audio") == 1);
    assert(be.userFiles.count("/polaroids/s0.raw") == 1);
    assert(be.userFiles.count("/audio/custom_bgm.adp") == 1);
    assert(sm.canWriteBytes(153600u));
    // Re-calling begin() is idempotent and does not remount or format!
    assert(sm.begin(be));
    assert(be.mountNoFormatCalls == 1 && be.mountWithFormatCalls == 0);
}

void testTransientMountFailureAndRetryRecovery() {
    FaultyStorageBackend be;
    be.failMountsRemaining = 2; // Fails 2 times, succeeds on 3rd try!
    be.userFiles.insert("/polaroids/s3.raw");
    StorageManager sm;
    assert(sm.begin(be, 3));
    assert(sm.currentState() == StorageState::Ready);
    assert(sm.lastMountAttempts() == 3);
    assert(be.mountNoFormatCalls == 3);
    assert(be.mountWithFormatCalls == 0); // NEVER auto-formats!
    assert(be.totalRetryDelayMs >= 80u);
    assert(be.userFiles.count("/polaroids/s3.raw") == 1);
}

void testPersistentMountFailureNeverFormats() {
    FaultyStorageBackend be;
    be.persistentMountFail = true;
    be.userFiles.insert("/polaroids/s1.raw");
    be.userFiles.insert("/audio/custom_alarm.adp");
    StorageManager sm;
    assert(!sm.begin(be, 3));
    assert(sm.currentState() == StorageState::MountFailed);
    assert(!sm.isMounted() && !sm.isReadable() && !sm.isWritable());
    assert(!sm.canWriteBytes(16u));
    assert(be.mountNoFormatCalls == 3);
    assert(be.mountWithFormatCalls == 0); // Strictly ZERO auto-format!
    // Existing user data untouched!
    assert(be.userFiles.count("/polaroids/s1.raw") == 1);
    assert(be.userFiles.count("/audio/custom_alarm.adp") == 1);

    // Later hardware/partition recovers -> non-destructive retry succeeds with all user files intact!
    be.persistentMountFail = false;
    assert(sm.retryMount(be, 2));
    assert(sm.currentState() == StorageState::Ready);
    assert(be.mountWithFormatCalls == 0);
    assert(be.userFiles.count("/polaroids/s1.raw") == 1);
    assert(be.userFiles.count("/audio/custom_alarm.adp") == 1);
}

void testLowSpaceReadOnlyAndWriteFailures() {
    // 1. LowSpace
    {
        FaultyStorageBackend be;
        be.totalCap = 1024u * 1024u;
        be.usedCap  = 1024u * 1024u - 100u * 1024u; // 100 KB free < 192 KB threshold
        StorageManager sm;
        assert(sm.begin(be));
        assert(sm.currentState() == StorageState::LowSpace);
        assert(sm.isReadable());
        assert(!sm.isWritable());
        assert(!sm.canWriteBytes(153600u));
        // Freeing space transitions back to Ready on refreshSpace()
        be.usedCap = 200u * 1024u;
        sm.refreshSpace(be);
        assert(sm.currentState() == StorageState::Ready);
        assert(sm.isWritable());
    }
    // 2. ReadOnly probe failure
    {
        FaultyStorageBackend be;
        be.failProbeWrite = true;
        be.userFiles.insert("/polaroids/s0.raw");
        StorageManager sm;
        assert(!sm.begin(be));
        assert(sm.currentState() == StorageState::ReadOnly);
        assert(sm.isMounted() && sm.isReadable() && !sm.isWritable());
        assert(be.mountWithFormatCalls == 0);
        assert(be.userFiles.count("/polaroids/s0.raw") == 1);
    }
    // 3. Repeated write failures escalate to RecoveryRequired without wiping
    {
        FaultyStorageBackend be;
        be.userFiles.insert("/polaroids/s0.raw");
        StorageManager sm;
        assert(sm.begin(be));
        sm.markWriteFailure(be);
        sm.markWriteFailure(be);
        assert(sm.currentState() == StorageState::Ready);
        sm.markWriteFailure(be);
        assert(sm.currentState() == StorageState::RecoveryRequired);
        assert(sm.isReadable() && !sm.isWritable());
        assert(be.mountWithFormatCalls == 0);
        assert(be.userFiles.count("/polaroids/s0.raw") == 1);
    }
    // 4. Dir creation failure degrades cleanly to RecoveryRequired without formatting
    {
        FaultyStorageBackend be;
        be.failMkdir = true;
        StorageManager sm;
        assert(!sm.begin(be));
        assert(sm.currentState() == StorageState::RecoveryRequired);
        assert(be.mountWithFormatCalls == 0);
    }
}

void testExplicitUserConfirmedFormatOnly() {
    FaultyStorageBackend be;
    be.persistentMountFail = true;
    be.userFiles.insert("/polaroids/s0.raw");
    StorageManager sm;
    assert(!sm.begin(be, 2));
    assert(sm.currentState() == StorageState::MountFailed);

    // Wrong / empty tokens MUST be rejected with zero format calls!
    assert(!sm.formatWithExplicitConfirmation(be, nullptr));
    assert(!sm.formatWithExplicitConfirmation(be, ""));
    assert(!sm.formatWithExplicitConfirmation(be, "YES"));
    assert(!sm.formatWithExplicitConfirmation(be, "CONFIRM_FORMAT"));
    assert(be.mountWithFormatCalls == 0);
    assert(be.userFiles.count("/polaroids/s0.raw") == 1);

    // Exact confirmation token initializes blank/unrecoverable partition cleanly!
    assert(sm.formatWithExplicitConfirmation(be, StorageFormatConfirmToken));
    assert(be.mountWithFormatCalls == 1);
    assert(sm.currentState() == StorageState::Ready);
    assert(sm.isWritable());
    assert(be.dirs.count("/polaroids") == 1 && be.dirs.count("/audio") == 1);
}

void testProvenBlankAutoInitSafety() {
    // 1. Pure byte-exact 0xFF buffer verifier
    {
        uint8_t buf[64];
        std::memset(buf, 0xFF, sizeof(buf));
        assert(!isBufferAllErasedFF(nullptr, 64));
        assert(!isBufferAllErasedFF(buf, 0));
        assert(isBufferAllErasedFF(buf, sizeof(buf)));
        buf[0] = 0xFE;
        assert(!isBufferAllErasedFF(buf, sizeof(buf)));
        buf[0] = 0xFF;
        buf[31] = 0x00;
        assert(!isBufferAllErasedFF(buf, sizeof(buf)));
        buf[31] = 0xFF;
        buf[63] = 0x7F;
        assert(!isBufferAllErasedFF(buf, sizeof(buf)));
    }
    // 2. Brand-new 100% erased (0xFF) partition auto-initializes cleanly on first boot!
    {
        FaultyStorageBackend be;
        be.persistentMountFail = true;
        be.provenBlankPartition = true;
        StorageManager sm;
        assert(sm.begin(be, 3));
        assert(sm.currentState() == StorageState::Ready);
        assert(sm.isMounted() && sm.isWritable());
        assert(sm.lastInitOutcome() == StorageInitOutcome::AutoInitializedBlank);
        assert(be.mountNoFormatCalls == 3);
        assert(be.blankCheckCalls == 1);
        assert(be.mountWithFormatCalls == 1);
        assert(be.dirs.count("/polaroids") == 1 && be.dirs.count("/audio") == 1);
    }
    // 3. Non-blank corrupted partition (even 1 non-0xFF byte) strictly refuses auto-format!
    {
        FaultyStorageBackend be;
        be.persistentMountFail = true;
        be.provenBlankPartition = false;
        be.userFiles.insert("/polaroids/s0.raw");
        StorageManager sm;
        assert(!sm.begin(be, 3));
        assert(sm.currentState() == StorageState::MountFailed);
        assert(be.mountWithFormatCalls == 0);
        assert(be.userFiles.count("/polaroids/s0.raw") == 1);
    }
    // 4. Read-only backend NEVER calls mount(true) even if blank check would return true!
    {
        FaultyStorageBackend be;
        be.persistentMountFail = true;
        be.readOnlyBackend = true;
        be.provenBlankPartition = true;
        StorageManager sm;
        assert(!sm.begin(be, 2));
        assert(sm.currentState() == StorageState::MountFailed);
        assert(be.blankCheckCalls == 0);
        assert(be.mountWithFormatCalls == 0);
    }
}

void testAutoFormatOnPersistentFailPolicy() {
    // 1. Healthy existing partition (even with transient retry failures): NEVER formats, preserves 100% data!
    {
        FaultyStorageBackend be;
        be.failMountsRemaining = 2;
        be.userFiles.insert("/polaroids/s0.raw");
        be.userFiles.insert("/audio/custom_bgm.adp");
        StorageManager sm;
        assert(sm.begin(be, 3, /*autoFormatOnPersistentFail=*/true));
        assert(sm.currentState() == StorageState::Ready);
        assert(be.mountNoFormatCalls == 3);
        assert(be.mountWithFormatCalls == 0);
        assert(be.userFiles.count("/polaroids/s0.raw") == 1);
        assert(be.userFiles.count("/audio/custom_bgm.adp") == 1);
    }
    // 2. Unmountable non-blank partition (e.g., WL-only tail or factory demo residue): auto-recovers cleanly!
    {
        FaultyStorageBackend be;
        be.persistentMountFail = true;
        be.provenBlankPartition = false;
        StorageManager sm;
        assert(sm.begin(be, 3, /*autoFormatOnPersistentFail=*/true));
        assert(sm.currentState() == StorageState::Ready);
        assert(sm.isMounted() && sm.isWritable());
        assert(sm.lastInitOutcome() == StorageInitOutcome::AutoRecoveredFormat);
        assert(be.mountNoFormatCalls == 3);
        assert(be.mountWithFormatCalls == 1);
        assert(be.dirs.count("/polaroids") == 1 && be.dirs.count("/audio") == 1);
    }
    // 3. Read-only backend NEVER auto-formats even when autoFormatOnPersistentFail=true!
    {
        FaultyStorageBackend be;
        be.persistentMountFail = true;
        be.readOnlyBackend = true;
        StorageManager sm;
        assert(!sm.begin(be, 2, /*autoFormatOnPersistentFail=*/true));
        assert(sm.currentState() == StorageState::MountFailed);
        assert(be.mountWithFormatCalls == 0);
    }
    // 4. Hardware format failure degrades cleanly to MountFailed without looping or crashing!
    {
        FaultyStorageBackend be;
        be.persistentMountFail = true;
        be.failFormatMount = true;
        StorageManager sm;
        assert(!sm.begin(be, 2, /*autoFormatOnPersistentFail=*/true));
        assert(sm.currentState() == StorageState::MountFailed);
        assert(std::strcmp(sm.lastErrorCode(), "AUTO_FMT_FAIL") == 0);
        assert(sm.lastInitOutcome() == StorageInitOutcome::Failed);
        assert(be.mountWithFormatCalls == 1);
    }
}

void testAudioBakerCooperativeStop() {
    const size_t fullCap = 240000u;
    std::vector<uint8_t> buf(fullCap, 0u);
    // 1. Pre-armed stopReq aborts immediately (0 bytes returned)
    {
        std::atomic<bool> stopReq{true};
        assert(bakeBuiltinAdpTrack(BuiltinAudioTrack::JukeUkulele, buf.data(), buf.size(), nullptr, &stopReq) == 0u);
    }
    // 2. Mid-track stopReq via yieldCb aborts cleanly on the very next 4096-sample checkpoint
    {
        static std::atomic<bool> *gStop = nullptr;
        static int gYields = 0;
        std::atomic<bool> stopReq{false};
        gStop = &stopReq;
        gYields = 0;
        auto onYield = []() {
            ++gYields;
            if (gYields >= 2 && gStop) gStop->store(true, std::memory_order_release);
        };
        const size_t aborted = bakeBuiltinAdpTrack(BuiltinAudioTrack::JukeUkulele, buf.data(), buf.size(), onYield, &stopReq);
        assert(aborted == 0u);
        assert(gYields == 2); // Stopped promptly right after 2nd yield instead of baking full 352,800 samples!
    }
    // 3. Uncancelled track bakes complete valid ADP1 buffer
    {
        std::atomic<bool> stopReq{false};
        const size_t n = bakeBuiltinAdpTrack(BuiltinAudioTrack::SfxFanfare, buf.data(), buf.size(), nullptr, &stopReq);
        const size_t expected = sizeof(AdpHeader) + (size_t(builtinTrackSamples(BuiltinAudioTrack::SfxFanfare)) + 1u) / 2u;
        assert(n == expected);
        AdpHeader hdr{};
        std::memcpy(&hdr, buf.data(), sizeof(hdr));
        assert(hdr.magic == AdpMagic && hdr.sampleRate == AdpSampleRate);
    }
}

void testStateStrings() {
    for (uint8_t s = 0; s <= uint8_t(StorageState::RecoveryRequired); ++s) {
        const auto st = static_cast<StorageState>(s);
        assert(storageStateAscii(st) && std::strlen(storageStateAscii(st)) > 0);
        assert(storageStateZh(st) && std::strlen(storageStateZh(st)) > 0);
    }
    assert(std::strcmp(storageInitOutcomeAscii(StorageInitOutcome::AutoInitializedBlank), "AUTO_INIT_BLANK") == 0);
    assert(storageInitOutcomeZh(StorageInitOutcome::AutoInitializedBlank) &&
           std::strlen(storageInitOutcomeZh(StorageInitOutcome::AutoInitializedBlank)) > 0);
    assert(std::strcmp(storageInitOutcomeAscii(StorageInitOutcome::AutoRecoveredFormat), "AUTO_RECOVER_FORMAT") == 0);
    assert(storageInitOutcomeZh(StorageInitOutcome::AutoRecoveredFormat) &&
           std::strlen(storageInitOutcomeZh(StorageInitOutcome::AutoRecoveredFormat)) > 0);
}

} // namespace

int main() {
    testNormalMount();
    testTransientMountFailureAndRetryRecovery();
    testPersistentMountFailureNeverFormats();
    testLowSpaceReadOnlyAndWriteFailures();
    testExplicitUserConfirmedFormatOnly();
    testProvenBlankAutoInitSafety();
    testAutoFormatOnPersistentFailPolicy();
    testAudioBakerCooperativeStop();
    testStateStrings();
    std::printf("storage_test: ALL PASS (9 test groups, WL-safe blank check + cold-boot auto-recovery + baker pause)\n");
    return 0;
}
