#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <random>
#include <set>
#include <string>
#include <vector>
#include "../src/storage_manager.h"
#include "../src/concurrency_guard.h"
#include "../src/gallery_index.h"
#include "../src/audio_upload_session.h"
#include "../src/diagnostics.h"
#include "support/faulty_gallery_fs.h"
#include "support/faulty_audio_fs.h"

using namespace aquarium;
using aquarium_test::FaultyGalleryFS;
using aquarium_test::FaultyAudioFS;
using aquarium_test::makeFrame;
using aquarium_test::makeValidAdp;

namespace {

class MockStorageBackend : public IStorageBackend {
public:
    size_t totalCap = 9u * 1024u * 1024u;
    size_t usedCap  = 512u * 1024u;
    bool mountFails = false;
    bool readOnlyBackend = false;
    bool failProbeWrite = false;
    bool failMkdir = false;
    int mountNoFormatCalls = 0;
    int mountWithFormatCalls = 0;
    int unmountCalls = 0;
    std::set<std::string> dirs;
    std::set<std::string> userFiles;

    bool mount(bool formatOnFail) override {
        if (formatOnFail) {
            ++mountWithFormatCalls;
            userFiles.clear();
            dirs.clear();
            usedCap = 16u * 1024u;
            mountFails = false;
            return true;
        }
        ++mountNoFormatCalls;
        return !mountFails;
    }
    void unmount() override { ++unmountCalls; }
    bool exists(const char *path) override { return path && (dirs.count(path) > 0 || userFiles.count(path) > 0); }
    bool mkdir(const char *path) override {
        if (readOnlyBackend || failMkdir || !path) return false;
        dirs.insert(path);
        return true;
    }
    bool remove(const char *path) override {
        if (readOnlyBackend || !path) return false;
        return userFiles.erase(path) > 0 || dirs.erase(path) > 0;
    }
    bool probeWritable(const char *probePath) override {
        (void)probePath;
        return !readOnlyBackend && !failProbeWrite;
    }
    size_t totalBytes() const override { return totalCap; }
    size_t usedBytes() const override { return usedCap; }
    bool isReadOnlyBackend() const override { return readOnlyBackend; }
};

// ============================================================================
// B16: Granular Storage Permissions + Safe Space Reclamation in LowSpace + 1,000 transitions!
// ============================================================================
void testB16LowSpaceReclamationAnd1000Transitions() {
    // 1. Verify permission matrix across LowSpace, Ready, ReadOnly, RecoveryRequired, MountFailed
    {
        MockStorageBackend be;
        be.totalCap = 1024u * 1024u;
        be.usedCap  = 1024u * 1024u - 100u * 1024u; // 100 KB free (< 192 KB LowSpace!)
        StorageManager sm;
        assert(sm.begin(be));
        assert(sm.currentState() == StorageState::LowSpace);
        assert(sm.canRead());
        assert(!sm.canCreate(153600u));
        assert(!sm.canReplace(50000u));
        assert(!sm.canAutoGenerateAssets());
        assert(sm.canDelete()); // B16: Deleting audio/photos ALLOWED in LowSpace!
        assert(sm.canCommitMetadata(GalleryMetaBytes)); // 100 KB >= 4 KB + 240 B!

        // Delete custom audio in LowSpace -> succeeds, frees space -> returns to Ready!
        FaultyAudioFS afs;
        const auto song = makeValidAdp(200000u, 0x5Au); // ~100 KB
        afs.files[audioSlotOfficialPath(AudioSlotId::Bgm1)] = song;
        assert(deleteCustomAudioSlot(afs, AudioSlotId::Bgm1, sm) == CommitResult::Success);
        assert(!afs.exists(audioSlotOfficialPath(AudioSlotId::Bgm1)));

        be.usedCap -= 120u * 1024u; // 220 KB free >= 192 KB
        sm.refreshSpace(be);
        assert(sm.currentState() == StorageState::Ready);
        assert(sm.canCreate(153600u));
        assert(sm.canAutoGenerateAssets());
    }

    // 2. Delete photo in LowSpace when headroom >= 4KB+240B -> succeeds and frees 153.6 KB!
    //    When headroom < 4KB+240B -> safely refuses BEFORE deleting any photo file!
    {
        FaultyGalleryFS gfs;
        GalleryIndexManager gm;
        assert(gm.loadAndRecover(gfs));
        std::vector<uint16_t> px;
        for (uint32_t s = 1; s <= 3; ++s) {
            makeFrame(s, px);
            assert(gm.savePhotoTx(gfs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }

        // Case 2a: Ultra-low space (< 4 KB free) -> deletePhotoTx refuses BEFORE deleting photo!
        gfs.capacityBytes = gfs.usedTotal() + 1024u; // Only 1 KB free!
        const auto filesBefore = gfs.files;
        assert(gm.deletePhotoTx(gfs, 0) == CommitResult::Failed);
        assert(gm.count() == 3);
        assert(gfs.files == filesBefore);

        // Case 2b: LowSpace with 16 KB free (< 192 KB, >= 4 KB + 240 B) -> photo delete SUCCEEDS & frees 153.6 KB!
        gfs.capacityBytes = gfs.usedTotal() + 16384u;
        assert(gm.savePhotoTx(gfs, px.data(), 2026, 12, 4) == CommitResult::Failed); // New photo still blocked!
        assert(gm.deletePhotoTx(gfs, 0) == CommitResult::Success);
        assert(gm.count() == 2);
        assert(gfs.freeBytes() > 160u * 1024u);
    }

    // 3. ReadOnly and RecoveryRequired STILL forbid ALL deletes!
    {
        MockStorageBackend be;
        be.failProbeWrite = true;
        StorageManager sm;
        assert(!sm.begin(be));
        assert(sm.currentState() == StorageState::ReadOnly);
        assert(sm.canRead());
        assert(!sm.canDelete() && !sm.canCreate(16u) && !sm.canCommitMetadata(16u) && !sm.canRecover());

        FaultyAudioFS afs;
        afs.files[audioSlotOfficialPath(AudioSlotId::Bgm1)] = makeValidAdp(2000u, 0x11u);
        assert(deleteCustomAudioSlot(afs, AudioSlotId::Bgm1, sm) == CommitResult::Failed);
        assert(afs.exists(audioSlotOfficialPath(AudioSlotId::Bgm1)));
    }

    // 4. Section 9.4 Stress: 1,000 randomized LowSpace <-> Ready state transitions!
    {
        std::mt19937 rng(0xB1601000u);
        MockStorageBackend be;
        be.totalCap = 4u * 1024u * 1024u;
        StorageManager sm;
        assert(sm.begin(be));
        for (int i = 0; i < 1000; ++i) {
            const size_t freeTarget = (rng() % 512u) * 1024u; // 0..511 KB
            be.usedCap = (be.totalCap > freeTarget) ? (be.totalCap - freeTarget) : be.totalCap;
            sm.refreshSpace(be);
            if (freeTarget < StorageManager::LowSpaceThresholdBytes) {
                assert(sm.currentState() == StorageState::LowSpace);
                assert(sm.canRead() && sm.canDelete() && !sm.canCreate(StorageManager::LowSpaceThresholdBytes));
                assert(!sm.canAutoGenerateAssets());
            } else {
                assert(sm.currentState() == StorageState::Ready);
                assert(sm.canRead() && sm.canDelete() && sm.canCreate(153600u));
            }
            assert(be.mountWithFormatCalls == 0);
        }
    }
}

// ============================================================================
// B17: Strict ZERO-write verification across ReadOnly / RecoveryRequired / MountFailed (1,000 ops!)
// ============================================================================
void testB17ReadOnlyAndRecoveryZeroMutations1000Ops() {
    // Prepare populated gallery (including legacy meta.bin AND orphan .raw) + populated audio (with .bak & .tmp)!
    FaultyGalleryFS gfsBase;
    GalleryIndexManager gmSeed;
    assert(gmSeed.loadAndRecover(gfsBase));
    std::vector<uint16_t> px, rd(GalleryFrameBytes / 2u);
    for (uint32_t s = 1; s <= 3; ++s) {
        makeFrame(s, px);
        assert(gmSeed.savePhotoTx(gfsBase, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
    }
    // Add an orphan raw file
    makeFrame(99, px);
    gfsBase.files["/polaroids/s12.raw"].assign(reinterpret_cast<const uint8_t *>(px.data()),
                                               reinterpret_cast<const uint8_t *>(px.data()) + GalleryFrameBytes);

    FaultyAudioFS afsBase;
    afsBase.files[audioSlotOfficialPath(AudioSlotId::Bgm1)] = makeValidAdp(2000u, 0x10u);
    afsBase.files[audioSlotTmpPath(AudioSlotId::Bgm1)]      = makeValidAdp(2000u, 0x11u);
    afsBase.files[audioSlotBakPath(AudioSlotId::Bgm2)]      = makeValidAdp(2000u, 0x20u); // Pending backup!
    afsBase.files[audioSlotTmpPath(AudioSlotId::Alarm)]     = makeValidAdp(2000u, 0x30u); // Pending tmp!

    // Also test legacy migration in InspectOnly mode -> loads into memory with ZERO writes!
    {
        FaultyGalleryFS legFs;
        uint8_t leg[8u + 6u * 8u]{};
        leg[0] = '7'; leg[1] = 'L'; leg[2] = 'O'; leg[3] = 'P';
        leg[4] = 1; leg[5] = 1; leg[6] = 1;
        leg[8 + 0] = 0xEA; leg[8 + 1] = 0x07; leg[8 + 2] = 12; leg[8 + 3] = 29; leg[8 + 4] = 1; leg[8 + 6] = 1;
        makeFrame(1, px);
        legFs.files["/polaroids/s0.raw"].assign(reinterpret_cast<const uint8_t *>(px.data()),
                                                reinterpret_cast<const uint8_t *>(px.data()) + GalleryFrameBytes);
        legFs.files[GalleryIndexManager::LegacyMeta].assign(leg, leg + sizeof(leg));
        legFs.readOnlyMode = true;
        legFs.mutations.reset();

        GalleryIndexManager gLeg;
        assert(gLeg.loadAndRecover(legFs, RecoveryMode::InspectOnly));
        assert(gLeg.galleryState() == GalleryState::ReadOnly);
        assert(gLeg.count() == 1);
        assert(gLeg.loadLogicalPhotoVerified(legFs, 0, rd.data()));
        assert(legFs.mutations.total() == 0); // Strictly ZERO writes, removes, renames, mkdirs, truncates!
    }

    // Section 9.4 Stress: 1,000 operations across ReadOnly, RecoveryRequired, MountFailed -> strictly 0 mutations!
    std::mt19937 rng(0xB1701000u);
    const StorageState restrictedStates[3] = {
        StorageState::ReadOnly, StorageState::RecoveryRequired, StorageState::MountFailed
    };
    for (int i = 0; i < 1000; ++i) {
        const StorageState st = restrictedStates[i % 3];
        FaultyGalleryFS gfs = gfsBase;
        FaultyAudioFS afs = afsBase;
        gfs.readOnlyMode = (st == StorageState::ReadOnly);
        gfs.unavailable  = (st == StorageState::MountFailed);
        afs.readOnlyMode = (st == StorageState::ReadOnly);
        afs.unavailable  = (st == StorageState::MountFailed);
        gfs.mutations.reset();
        afs.mutations.reset();
        const auto gBefore = gfs.files;
        const auto aBefore = afs.files;

        // 1. Gallery boot inspect + browse + blocked save/delete
        GalleryIndexManager gm;
        const bool loaded = gm.loadAndRecover(gfs, RecoveryMode::InspectOnly);
        if (st == StorageState::MountFailed) {
            assert(!loaded);
        } else {
            assert(loaded && gm.galleryState() == GalleryState::ReadOnly);
            assert(gm.loadLogicalPhotoVerified(gfs, uint8_t(rng() % 3u), rd.data()));
        }
        assert(!gm.canSave() && !gm.canDelete());
        assert(gm.savePhotoTx(gfs, px.data(), 2026, 12, 29) == CommitResult::Failed);
        assert(gm.deletePhotoTx(gfs, 0) == CommitResult::Failed);

        // 2. Audio boot inspect + blocked upload
        const auto arep = recoverAllAudioSlots(afs, RecoveryMode::InspectOnly);
        assert(arep.inspectOnly);
        AudioUploadSession sess;
        assert(!sess.begin(afs, st, false, "bgm", 1024u));

        // STRICT B17 ASSERTION: ZERO mutating FS calls occurred!
        assert(gfs.mutations.writeCount == 0 && gfs.mutations.removeCount == 0 &&
               gfs.mutations.renameCount == 0 && gfs.mutations.mkdirCount == 0 &&
               gfs.mutations.truncateCount == 0);
        assert(afs.mutations.writeCount == 0 && afs.mutations.removeCount == 0 &&
               afs.mutations.renameCount == 0 && afs.mutations.mkdirCount == 0 &&
               afs.mutations.truncateCount == 0);
        assert(gfs.files == gBefore && afs.files == aBefore);
    }
}

// ============================================================================
// B18: Maintenance Coordinator Timeout PROHIBITS Unmount + 1,000 Timeout Stress!
// ============================================================================
void testB18MaintenanceCoordinatorAnd1000Timeouts() {
    // 1. Active background task blocks maintenance -> timeout returns false -> ZERO unmounts!
    {
        StorageMaintenanceCoordinator coord;
        MockStorageBackend be;
        std::atomic<bool> bgBaker{true};
        std::atomic<bool> polaroidLoader{false};
        uint32_t simMs = 0xFFFFFF80u; // Crosses 32-bit millis() wrap!

        const bool entered = coord.beginMaintenance(
            200u,
            [&]() {},
            [&]() { return bgBaker.load() || polaroidLoader.load(); },
            [&]() { return simMs; },
            [&]() { simMs += 20u; });
        assert(!entered);
        // Because entered == false, caller MUST NOT unmount FFat!
        assert(!coord.isMaintenanceRequestedOrActive()); // Cleanly released on timeout!
        assert(be.unmountCalls == 0);

        // Normal user lease can re-enter after aborted maintenance!
        {
            StorageAccessLease lease(&coord);
            assert(lease.ownsLease());
            assert(coord.activeUserCount() == 1u);
        }
        assert(coord.activeUserCount() == 0u);
    }

    // 2. Maintenance blocks NEW users from entering while waiting for existing user to finish!
    {
        StorageMaintenanceCoordinator coord;
        StorageAccessLease activeUpload(&coord);
        assert(activeUpload.ownsLease());

        uint32_t simMs = 100u;
        int ticks = 0;
        bool stopSignaled = false;
        const bool entered = coord.beginMaintenance(
            300u,
            [&]() { stopSignaled = true; },
            [&]() { return false; },
            [&]() { return simMs; },
            [&]() {
                simMs += 25u;
                // While waiting, any new user attempting to start MUST be rejected!
                StorageAccessLease intruder(&coord);
                assert(!intruder.ownsLease());
                if (++ticks == 4) activeUpload.releaseEarly();
            });
        assert(entered && stopSignaled);
        assert(coord.isMaintenanceActive());
        // While maintenance active, new users are blocked!
        {
            StorageAccessLease blocked(&coord);
            assert(!blocked.ownsLease());
        }
        coord.endMaintenance();
        assert(!coord.isMaintenanceRequestedOrActive());
        {
            StorageAccessLease resumed(&coord);
            assert(resumed.ownsLease());
        }
    }

    // 3. Section 9.4 Stress: 1,000 simulated maintenance timeouts -> strictly 0 illegal unmounts!
    {
        std::mt19937 rng(0xB1801000u);
        StorageMaintenanceCoordinator coord;
        int illegalUnmounts = 0;
        for (int i = 0; i < 1000; ++i) {
            const bool stuckLease = (rng() % 3u) == 0u;
            const bool stuckAudio = !stuckLease && ((rng() % 2u) == 0u);
            const bool stuckBg    = !stuckLease && !stuckAudio;

            StorageAccessLease held(stuckLease ? &coord : nullptr);
            uint32_t simMs = rng(); // Random 32-bit start including near-wrap!
            const uint32_t timeoutMs = 50u + (rng() % 200u);

            const bool ok = coord.beginMaintenance(
                timeoutMs,
                [&]() {},
                [&]() { return stuckAudio || stuckBg; },
                [&]() { return simMs; },
                [&]() { simMs += 15u; });
            assert(!ok);
            if (ok) ++illegalUnmounts;
            assert(!coord.isMaintenanceRequestedOrActive());
        }
        assert(illegalUnmounts == 0);
        assert(coord.maintenanceTimeouts() == 1000u);
    }
}

// ============================================================================
// B19: Distinguish Remount vs Blank-Partition Init (Preserves Existing Valid FS!)
// ============================================================================
void testB19DistinctRemountAndBlankInitSemantics() {
    // 1. Existing healthy partition: initializeBlankStorage() tries mount(false) FIRST & preserves data!
    {
        MockStorageBackend be;
        be.userFiles.insert("/polaroids/s0.raw");
        be.userFiles.insert("/audio/custom_bgm.adp");
        StorageManager sm;
        const auto out = sm.initializeBlankStorage(be, StorageFormatConfirmToken);
        assert(out == StorageInitOutcome::AlreadyInitializedPreserved);
        assert(be.mountWithFormatCalls == 0); // NEVER formatted valid partition!
        assert(be.userFiles.count("/polaroids/s0.raw") == 1);
        assert(be.userFiles.count("/audio/custom_bgm.adp") == 1);
        assert(sm.currentState() == StorageState::Ready);
    }

    // 2. Genuinely unmountable blank partition: wrong token rejected; exact token initializes fresh!
    {
        MockStorageBackend be;
        be.mountFails = true;
        StorageManager sm;
        assert(!sm.begin(be, 2));
        assert(sm.currentState() == StorageState::MountFailed);
        assert(be.mountWithFormatCalls == 0);

        // Plain retryMount NEVER formats!
        assert(!sm.retryMount(be, 2));
        assert(be.mountWithFormatCalls == 0);

        // Bad confirm token rejected!
        assert(sm.initializeBlankStorage(be, "BAD") == StorageInitOutcome::ConfirmRequired);
        assert(be.mountWithFormatCalls == 0);

        // Exact token initializes blank partition!
        assert(sm.initializeBlankStorage(be, StorageFormatConfirmToken) == StorageInitOutcome::InitializedFresh);
        assert(be.mountWithFormatCalls == 1);
        assert(sm.currentState() == StorageState::Ready);
        assert(be.dirs.count("/polaroids") == 1 && be.dirs.count("/audio") == 1);
    }
}

// ============================================================================
// B20: Diagnostics JSON Unknown-Fields (null, never 0!) + Zero Secrets!
// ============================================================================
void testB20DiagnosticsJsonAndUnknownFields() {
    // 1. Unmounted / unknown state emits explicit null for FS capacity (NEVER 0!)
    DeviceHealthSnapshot unmounted{};
    unmounted.storageState = StorageState::MountFailed;
    unmounted.fsSpaceValid = false;
    unmounted.fsLastErr = "MOUNT_ERR";
    unmounted.fsLastRecovery = StorageInitOutcome::Failed;
    unmounted.galleryState = GalleryState::Corrupt;
    unmounted.orphanPhotos = 4;
    unmounted.indeterminateTx = 1;
    unmounted.audioPendingMask = 0b00101u; // 2 pending slots
    unmounted.audioCorruptMask = 0b00010u;
    unmounted.audioHadIoErr = true;

    char buf[1536]{};
    const size_t n = formatDeviceHealthJson(unmounted, buf, sizeof(buf));
    assert(n > 150u && n < sizeof(buf));
    const std::string js(buf);
    assert(js.find("\"state\":\"MOUNT_FAIL\"") != std::string::npos);
    assert(js.find("\"readable\":false,\"writable\":false,\"can_del\":false") != std::string::npos);
    assert(js.find("\"total_kb\":null,\"used_kb\":null,\"free_kb\":null") != std::string::npos);
    assert(js.find("\"last_err\":\"MOUNT_ERR\"") != std::string::npos);
    assert(js.find("\"orphan\":4,\"indet\":1") != std::string::npos);
    assert(js.find("\"pending\":2,\"corrupt_mask\":2,\"io_err\":true") != std::string::npos);
    assert(js.find("pass") == std::string::npos && js.find("ssid") == std::string::npos);
}

} // namespace

int main() {
    testB16LowSpaceReclamationAnd1000Transitions();
    testB17ReadOnlyAndRecoveryZeroMutations1000Ops();
    testB18MaintenanceCoordinatorAnd1000Timeouts();
    testB19DistinctRemountAndBlankInitSemantics();
    testB20DiagnosticsJsonAndUnknownFields();
    std::printf("storage_permissions_test: ALL PASS (B16 LowSpace+1k, B17 0-write+1k, B18 maint-timeout+1k, B19 distinct init, B20 health JSON)\n");
    return 0;
}
