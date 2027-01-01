// Formal Strengthened 3-Round Regression Suite (V43.9 B11-B14, V43.9.1 B21-B24, V43.9.2 B25-B28)
// Uses shared tests/support/ headers cleanly (no #define main / #include .cpp hacks),
// strengthens content assertions, and verifies forward recovery & normal operation paths!
#include <cassert>
#include <cstdio>
#include <vector>
#include "../src/storage_manager.h"
#include "../src/gallery_index.h"
#include "../src/gallery_recovery.h"
#include "../src/audio_upload_session.h"
#include "support/faulty_gallery_fs.h"
#include "support/faulty_audio_fs.h"

using namespace aquarium;
using aquarium_test::FaultyGalleryFS;
using aquarium_test::FaultyAudioFS;
using aquarium_test::makeFrame;
using aquarium_test::frameIdFromPixels;
using aquarium_test::makeValidAdp;

namespace {

struct MockStorageBackend : IStorageBackend {
    size_t totalCap = 9u * 1024u * 1024u;
    size_t usedCap = 64u * 1024u;
    bool mounted = false;
    bool mount(bool) override { mounted = true; return true; }
    void unmount() override { mounted = false; }
    size_t totalBytes() const override { return mounted ? totalCap : 0u; }
    size_t usedBytes() const override { return mounted ? usedCap : 0u; }
    bool exists(const char *) override { return true; }
    bool mkdir(const char *) override { return true; }
    bool remove(const char *) override { return true; }
    bool probeWritable(const char *) override { return mounted; }
};

// Round 1 (V43.9 -> V43.9.1): B11, B12, B13, B14
void testRound1RegressionB11ToB14() {
    // B11: Preserve sole valid audio backup after rename failure
    {
        FaultyAudioFS audio;
        const auto golden = makeValidAdp(500u, 2u);
        audio.files[audioSlotBakPath(AudioSlotId::Bgm1)] = golden;
        audio.failRenameAt = 1;
        recoverAllAudioSlots(audio);
        assert(audio.files.count(audioSlotBakPath(AudioSlotId::Bgm1)) == 1u);
        assert(audio.files.at(audioSlotBakPath(AudioSlotId::Bgm1)) == golden);
    }

    // Seed 2 valid photos
    FaultyGalleryFS base;
    GalleryIndexManager g;
    assert(g.loadAndRecover(base));
    std::vector<uint16_t> px, rd(GalleryFrameBytes / 2u);
    for (uint32_t i = 1u; i <= 2u; ++i) {
        makeFrame(i, px);
        assert(g.savePhoto(base, px.data(), 2026, 12, 29));
    }

    // B12: Recover both photos byte-exact after transient latest index read error
    {
        auto fs = base;
        fs.failReadCountdown = g.isActiveSlotB() ? 2 : 1;
        GalleryIndexManager boot, next;
        assert(boot.loadAndRecover(fs));
        assert(next.loadAndRecover(fs) && next.count() == 2u);
        assert(next.loadLogicalPhotoVerified(fs, 0, rd.data()) && frameIdFromPixels(rd) == 2u);
        assert(next.loadLogicalPhotoVerified(fs, 1, rd.data()) && frameIdFromPixels(rd) == 1u);
    }

    // B13: Block overwrites & preserve all bytes when both indexes are corrupt
    {
        auto fs = base;
        fs.files[g.MetaPathA].clear();
        fs.files[g.MetaPathB].clear();
        const auto before = fs.files;
        GalleryIndexManager boot;
        assert(!boot.loadAndRecover(fs));
        makeFrame(99u, px);
        assert(!boot.savePhoto(fs, px.data(), 2026, 12, 29));
        assert(before == fs.files);
    }

    // B14: Reported deletion result agrees with reboot after index readback failure
    {
        auto fs = base;
        GalleryIndexManager boot, next;
        assert(boot.loadAndRecover(fs));
        fs.failReadCountdown = 1;
        const bool deleted = boot.deletePhoto(fs, 0);
        assert(next.loadAndRecover(fs));
        assert(next.count() == (deleted ? 1u : 2u));
    }
}

// Round 2 (V43.9.1 -> V43.9.2): B21, B22, B23, B24
void testRound2RegressionB21ToB24() {
    StorageManager sm;
    MockStorageBackend be;
    assert(sm.begin(be));

    // B23: Audio deletion survives restart after backup removal fails
    {
        FaultyAudioFS audio;
        const auto id = AudioSlotId::Bgm1;
        const auto off = audioSlotOfficialPath(id);
        audio.files[off] = makeValidAdp(2000u, 1u);
        audio.files[audioSlotBakPath(id)] = makeValidAdp(2000u, 2u);
        audio.failRemoveAt = 2;
        const auto res = deleteCustomAudioSlot(audio, id, sm);
        recoverAllAudioSlots(audio);
        assert(res == CommitResult::Success);
        assert(!audio.files.count(off));
    }

    // Prepare 12-photo gallery
    FaultyGalleryFS fs;
    GalleryIndexManager g;
    assert(g.loadAndRecover(fs));
    std::vector<uint16_t> px;
    for (uint32_t i = 1u; i <= 12u; ++i) {
        makeFrame(i, px);
        assert(g.savePhoto(fs, px.data(), 2026, 12, 30));
    }

    // B24: Low-space cold boot (100 KiB free) allows photo deletion & frees space!
    {
        be.usedCap = be.totalCap - 100u * 1024u;
        sm.refreshSpace(be);
        assert(sm.canCommitMetadata(GalleryMetaBytes));
        GalleryIndexManager boot;
        assert(boot.loadAndRecover(fs, sm.recommendedRecoveryMode()));
        assert(boot.canDelete() && !boot.canSave());
        FaultyGalleryFS delFs = fs;
        assert(boot.deletePhotoTx(delFs, 0) == CommitResult::Success && boot.count() == 11u);
    }

    // B22: Failed FFat-style boolean exists probe never leaves stale album writable
    {
        struct BoolProbe : FaultyGalleryFS {
            std::string failOnce;
            bool exists(const char *path) override {
                if (failOnce == path) {
                    failOnce.clear();
                    return false;
                }
                return files.count(path) > 0;
            }
            FileCheckResult probeExists(const char *path) override {
                return IGalleryFS::probeExists(path);
            }
        } realProbe;
        realProbe.files = fs.files;
        realProbe.failOnce = g.isActiveSlotB() ? g.MetaPathB : g.MetaPathA;
        GalleryIndexManager retry;
        assert(retry.loadAndRecover(realProbe));
        assert(retry.count() == 12u || !retry.canSave());
    }

    // B21: Corrupt newest meta preserves unindexed 12th photo across consecutive shots
    {
        auto f = fs;
        auto &latest = f.files[g.isActiveSlotB() ? g.MetaPathB : g.MetaPathA];
        latest[0] ^= 1u;
        const uint8_t p12 = g.physicalSlotAt(0);
        char p12Path[32];
        formatGallerySlotPath(p12, p12Path);
        const auto golden12 = f.files.at(p12Path);

        GalleryIndexManager boot;
        assert(boot.loadAndRecover(f));
        assert(boot.count() == 11u && boot.orphanPhotoFileCount() == 1u);
        makeFrame(99u, px);
        assert(!boot.savePhoto(f, px.data(), 2026, 12, 30));
        makeFrame(100u, px);
        assert(!boot.savePhoto(f, px.data(), 2026, 12, 30));
        assert(f.files.at(p12Path) == golden12);
    }
}

// Round 3 (V43.9.2 -> V43.9.3): B25, B26, B27, B28 + Strengthened Content & Forward Recovery!
void testRound3RegressionB25ToB28Strengthened() {
    std::vector<uint16_t> px, rd(GalleryFrameBytes / 2u);
    FaultyGalleryFS fs;
    GalleryIndexManager g;
    assert(g.loadAndRecover(fs));
    for (uint32_t i = 1u; i <= 14u; ++i) {
        makeFrame(i, px);
        assert(g.savePhoto(fs, px.data(), 2026, 12, 30));
    }
    const uint8_t newestPhys = g.physicalSlotAt(0);
    char path[32];
    formatGallerySlotPath(newestPhys, path);
    const auto original14 = fs.files.at(path);
    const char *activeMeta = g.isActiveSlotB() ? g.MetaPathB : g.MetaPathA;

    // B25: Both CRC-invalid AND completely missing newest index protect recycled slot byte-exact,
    // AND allow user recovery + normal saving afterward!
    for (bool missing : {false, true}) {
        auto f = fs;
        if (missing) f.files.erase(activeMeta);
        else f.files.at(activeMeta)[0] ^= 1u;

        GalleryIndexManager boot;
        assert(boot.loadAndRecover(f));
        assert(boot.orphanPhotoFileCount() == 1u && !boot.canSave());
        for (uint32_t a = 0u; a < 2u; ++a) {
            makeFrame(100u + a, px);
            assert(!boot.savePhoto(f, px.data(), 2026, 12, 30));
        }
        assert(f.files.count(path) == 1u && f.files.at(path) == original14);

        // Forward progress: recover photo #14 -> full 12-photo Ready album -> save #15 succeeds!
        assert(boot.recoverSingleOrphanPhotoTx(f, newestPhys) == CommitResult::Success);
        assert(boot.count() == 12u && boot.canSave());
        assert(boot.loadLogicalPhotoVerified(f, 0, rd.data()) && frameIdFromPixels(rd) == 14u);
        makeFrame(15u, px);
        assert(boot.savePhoto(f, px.data(), 2026, 12, 30));
    }

    // B26: Power cut after writing complete photo #15 into previously retired slot ->
    // preserved byte-exact, previewable, exportable, and recoverable after freeing 1 slot!
    {
        auto interrupted = fs;
        auto candidate = fs;
        auto staged = g;
        makeFrame(15u, px);
        assert(staged.savePhoto(candidate, px.data(), 2026, 12, 30));
        const uint8_t stagedPhys = staged.physicalSlotAt(0);
        char stagedPath[32];
        formatGallerySlotPath(stagedPhys, stagedPath);
        interrupted.files[stagedPath] = candidate.files.at(stagedPath);

        GalleryIndexManager resumed;
        assert(resumed.loadAndRecover(interrupted));
        assert(resumed.orphanPhotoFileCount() == 1u);
        assert(resumed.classifyPhysicalSlot(interrupted, stagedPhys) == PhysicalSlotState::RecoverableOrphan);
        makeFrame(16u, px);
        assert(!resumed.savePhoto(interrupted, px.data(), 2026, 12, 30));
        assert(interrupted.files.at(stagedPath) == candidate.files.at(stagedPath));

        // Full-album recovery path (free 1 formal slot -> adopt #15 -> Ready -> save #16!)
        assert(resumed.canFreeSlotForRecovery());
        assert(resumed.deletePhoto(interrupted, 11));
        assert(resumed.recoverSingleOrphanPhotoTx(interrupted, stagedPhys) == CommitResult::Success);
        assert(resumed.count() == 12u && resumed.canSave());
        assert(resumed.loadLogicalPhotoVerified(interrupted, 0, rd.data()) && frameIdFromPixels(rd) == 15u);
        assert(resumed.savePhoto(interrupted, px.data(), 2026, 12, 30));
    }

    // B27: Physical removal fails after logical delete + latest index corrupts ->
    // photo #14 stays deleted, content strictly inaccessible via formal album AND recovery inventory!
    {
        auto f = fs;
        auto gm = g;
        f.failRemove = true;
        assert(gm.deletePhoto(f, 0));
        f.failRemove = false;
        f.files.at(gm.isActiveSlotB() ? gm.MetaPathB : gm.MetaPathA)[0] ^= 1u;

        GalleryIndexManager reboot;
        assert(reboot.loadAndRecover(f));
        assert(reboot.count() == 11u);
        for (uint8_t k = 0u; k < reboot.count(); ++k) {
            assert(reboot.loadLogicalPhotoVerified(f, k, rd.data()));
            assert(frameIdFromPixels(rd) != 14u);
        }
        RecoveryInventory inv{};
        scanRecoveryCandidates(reboot, f, inv);
        assert(inv.count == 0u);

        // B28: Repeated reads of 1 damaged photo count it ONCE!
        const uint8_t phys = reboot.physicalSlotAt(0);
        char bad[32];
        formatGallerySlotPath(phys, bad);
        f.files[bad][0] ^= 1u;
        for (int i = 0; i < 20; ++i) {
            assert(!reboot.loadPhysicalSlotVerified(f, phys, rd.data()));
        }
        assert(reboot.corruptPhotoCount() == 1u);
        assert(reboot.totalReadFailureCount() == 20u);
    }
}

} // namespace

int main() {
    testRound1RegressionB11ToB14();
    testRound2RegressionB21ToB24();
    testRound3RegressionB25ToB28Strengthened();
    std::printf("v4392_regression_test: ALL PASS (all 3 rounds B11-B14, B21-B24, B25-B28 strengthened + forward recovery)\n");
    return 0;
}
