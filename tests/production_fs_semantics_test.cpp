#include <cassert>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <random>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#include "../src/ffat_file_probe.h"
#include "../src/gallery_index.h"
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

// Models an FFat-style boolean-only adapter (like pre-V43.9.2 FFat.exists()) where exists() can return
// `false` transiently OR persistently without exposing errno!
class BoolOnlyGalleryFS : public FaultyGalleryFS {
public:
    std::string failExistsOncePath;
    std::string failExistsAlwaysPath;
    bool alsoFailFileSizeOnAlways = true;

    bool exists(const char *path) override {
        if (!path) return false;
        if (failExistsOncePath == path) {
            failExistsOncePath.clear();
            return false;
        }
        if (failExistsAlwaysPath == path) return false;
        return files.count(path) > 0;
    }
    bool fileSize(const char *path, size_t &outSize) override {
        outSize = 0u;
        if (!path) return false;
        if (alsoFailFileSizeOnAlways && failExistsAlwaysPath == path) return false;
        auto it = files.find(path);
        if (it == files.end()) return false;
        outSize = it->second.size();
        return true;
    }
    FileCheckResult probeExists(const char *path) override {
        return IGalleryFS::probeExists(path);
    }
    FileCheckResult statFile(const char *path, size_t &outSize) override {
        return IGalleryFS::statFile(path, outSize);
    }
};

// ============================================================================
// 1. Direct Production POSIX stat() + errno Classifier & Path Safety Tests
// ============================================================================
void testPosixPathAndErrnoClassification() {
    // Path validation & truncation rejection
    char full[32]{};
    assert(buildVfsFullPath("/ffat", "/polaroids/s0.raw", full, sizeof(full)));
    assert(std::strcmp(full, "/ffat/polaroids/s0.raw") == 0);
    assert(buildVfsFullPath("/ffat/", "/audio/a.adp", full, sizeof(full)));
    assert(std::strcmp(full, "/ffat/audio/a.adp") == 0);
    assert(!buildVfsFullPath("/ffat", "no_leading_slash", full, sizeof(full)));
    assert(!buildVfsFullPath("/ffat", "/polaroids/../secret", full, sizeof(full)));
    assert(!buildVfsFullPath("/ffat", "/polaroids/this_path_is_definitely_too_long_for_32_bytes.raw", full, sizeof(full)));
    assert(!buildVfsFullPath("", "/a", full, sizeof(full)));

    // Exhaustive errno & mount-state classification matrix
    // 1. Regular file on mounted FS -> Valid
    assert(classifyPosixStatResult(true, 0, 0, true, false, false) == FileCheckResult::Valid);
    // 2. Directory rejected when regular file expected, accepted when allowDir=true
    assert(classifyPosixStatResult(true, 0, 0, false, true, false) == FileCheckResult::InvalidFormat);
    assert(classifyPosixStatResult(true, 0, 0, false, true, true) == FileCheckResult::Valid);
    // 3. Confirmed mounted + ENOENT / ENOTDIR -> NotFound
    assert(classifyPosixStatResult(true, -1, ENOENT, false, false) == FileCheckResult::NotFound);
    assert(classifyPosixStatResult(true, -1, ENOTDIR, false, false) == FileCheckResult::NotFound);
    // 4. UNMOUNTED + ENOENT -> IoError (NEVER NotFound!)
    assert(classifyPosixStatResult(false, -1, ENOENT, false, false) == FileCheckResult::IoError);
    assert(classifyPosixStatResult(false, 0, 0, true, false) == FileCheckResult::IoError);
    // 5. Open-file handle exhaustion (EMFILE/ENFILE) & EBUSY -> Busy (NEVER NotFound!)
    assert(classifyPosixStatResult(true, -1, EMFILE, false, false) == FileCheckResult::Busy);
    assert(classifyPosixStatResult(true, -1, ENFILE, false, false) == FileCheckResult::Busy);
    assert(classifyPosixStatResult(true, -1, EBUSY, false, false) == FileCheckResult::Busy);
    // 6. OOM -> OutOfMemory
    assert(classifyPosixStatResult(true, -1, ENOMEM, false, false) == FileCheckResult::OutOfMemory);
    // 7. Hardware / VFS I/O errors -> IoError
    assert(classifyPosixStatResult(true, -1, EIO, false, false) == FileCheckResult::IoError);
    assert(classifyPosixStatResult(true, -1, ENODEV, false, false) == FileCheckResult::IoError);
    assert(classifyPosixStatResult(true, -1, EROFS, false, false) == FileCheckResult::IoError);
    assert(classifyPosixStatResult(true, -1, EACCES, false, false) == FileCheckResult::IoError);
    // 8. Unknown or zero errno after failed stat() -> Unknown (NEVER NotFound!)
    assert(classifyPosixStatResult(true, -1, 0, false, false) == FileCheckResult::Unknown);
    assert(classifyPosixStatResult(true, -1, 9999, false, false) == FileCheckResult::Unknown);

    // Open-after-stat classification (EMFILE/ENOMEM/EIO never drop to NotFound)
    assert(classifyPosixOpenError(true, EMFILE) == FileCheckResult::Busy);
    assert(classifyPosixOpenError(true, ENOMEM) == FileCheckResult::OutOfMemory);
    assert(classifyPosixOpenError(true, EIO) == FileCheckResult::IoError);
    assert(classifyPosixOpenError(true, 0) == FileCheckResult::IoError);
    assert(classifyPosixOpenError(false, ENOENT) == FileCheckResult::IoError);

    // Injectable stat probe + bounded retry test
    int attempts = 0;
    const FileProbeResult rBusyThenOk = probeFileWithBoundedRetry([&]() {
        return probePosixFileWithStat(true, "/ffat", "/polaroids/meta_a.bin",
                                      [&](const char *, struct stat *st, int &err) -> int {
                                          if (++attempts == 1) {
                                              err = EMFILE;
                                              return -1;
                                          }
                                          st->st_mode = S_IFREG | 0644;
                                          st->st_size = 240;
                                          return 0;
                                      });
    }, 2u);
    assert(attempts == 2 && rBusyThenOk.status == FileCheckResult::Valid && rBusyThenOk.size == 240u);

    // Real host POSIX ::stat() verification on temporary directory (Cases 8, 10)
    char tmpl[] = "/tmp/aq_v4392_probe_XXXXXX";
    char *dir = ::mkdtemp(tmpl);
    assert(dir != nullptr);
    const std::string subDir = std::string(dir) + "/polaroids";
    assert(::mkdir(subDir.c_str(), 0700) == 0);
    const std::string filePath = subDir + "/s0.raw";
    {
        std::ofstream ofs(filePath, std::ios::binary);
        std::vector<uint8_t> bytes(1024u, 0x5Au);
        ofs.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    const auto pValid = probePosixFile(true, dir, "/polaroids/s0.raw", false);
    assert(pValid.status == FileCheckResult::Valid && pValid.size == 1024u && !pValid.isDirectory);
    const auto pDirAsFile = probePosixFile(true, dir, "/polaroids", false);
    assert(pDirAsFile.status == FileCheckResult::InvalidFormat && pDirAsFile.isDirectory);
    const auto pDirOk = probePosixFile(true, dir, "/polaroids", true);
    assert(pDirOk.status == FileCheckResult::Valid && pDirOk.isDirectory);
    const auto pMissing = probePosixFile(true, dir, "/polaroids/s9.raw", false);
    assert(pMissing.status == FileCheckResult::NotFound && pMissing.systemError == ENOENT);
    const auto pUnmounted = probePosixFile(false, dir, "/polaroids/s9.raw", false);
    assert(pUnmounted.status == FileCheckResult::IoError);

    ::unlink(filePath.c_str());
    ::rmdir(subDir.c_str());
    ::rmdir(dir);
}

// ============================================================================
// 2. All 14 B22 Scenarios (Boolean exists() Failure, Audio/Gallery/Slot Probes)
// ============================================================================
void testB22All14ProbeFailureScenarios() {
    // Seed a 12-photo gallery (MetaA = 11 photos, MetaB = 12 photos)
    FaultyGalleryFS base;
    GalleryIndexManager seed;
    assert(seed.loadAndRecover(base));
    std::vector<uint16_t> px, rd(GalleryFrameBytes / 2u);
    for (uint32_t s = 1; s <= 12; ++s) {
        makeFrame(s, px);
        assert(seed.savePhotoTx(base, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
    }
    const char *latestPath = seed.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
    const char *olderPath  = seed.isActiveSlotB() ? GalleryIndexManager::MetaPathA : GalleryIndexManager::MetaPathB;
    (void)olderPath;

    // Scenario 1 & 3: Latest index boolean exists() fails ONCE -> cross-check recovers full 12-photo album!
    {
        BoolOnlyGalleryFS fs;
        fs.files = base.files;
        fs.failExistsOncePath = latestPath;
        GalleryIndexManager gm;
        assert(gm.loadAndRecover(fs));
        assert(gm.count() == 12 && gm.canSave());
    }

    // Scenario 2 & 3 & 13 & 14: Latest index boolean exists() fails PERSISTENTLY (even fileSize returns false!) ->
    // Backup (11 photos) loads, detects 12th photo as RecoverableOrphan, locks writes (Degraded, !canSave),
    // consecutive save/delete attempts are blocked, and reboot with probe restored recovers ALL 12 photos!
    {
        BoolOnlyGalleryFS fs;
        fs.files = base.files;
        fs.failExistsAlwaysPath = latestPath;
        fs.alsoFailFileSizeOnAlways = true;
        const auto snap = fs.files;

        GalleryIndexManager gm;
        assert(gm.loadAndRecover(fs));
        assert(gm.count() == 11);
        assert(gm.orphanPhotoFileCount() == 1);
        assert(gm.galleryState() == GalleryState::Degraded);
        assert(!gm.canSave() && !gm.canDelete());
        for (int k = 0; k < 5; ++k) {
            makeFrame(90u + uint32_t(k), px);
            assert(gm.savePhotoTx(fs, px.data(), 2026, 12, 30) == CommitResult::Failed);
            assert(gm.deletePhotoTx(fs, 0) == CommitResult::Failed);
        }
        assert(fs.files == snap); // Zero damage to hidden latestMeta or 12th photo!

        // Scenario 12 & 14: Probe recovers on reboot -> full 12-photo album Ready!
        fs.failExistsAlwaysPath.clear();
        GalleryIndexManager rb;
        assert(rb.loadAndRecover(fs));
        assert(rb.count() == 12 && rb.galleryState() == GalleryState::Ready && rb.canSave());
        assert(rb.loadLogicalPhotoVerified(fs, 0, rd.data()) && frameIdFromPixels(rd) == 12);
    }

    // Scenario 4: Both A & B indexes hit probeExists error -> RecoveryRequired, 0 mutations, writes blocked!
    {
        FaultyGalleryFS fs = base;
        fs.unavailable = true;
        const auto snap = fs.files;
        fs.mutations.reset();
        GalleryIndexManager gm;
        assert(!gm.loadAndRecover(fs));
        assert(gm.galleryState() == GalleryState::RecoveryRequired);
        assert(!gm.canSave() && !gm.canDelete());
        makeFrame(77, px);
        assert(gm.savePhotoTx(fs, px.data(), 2026, 12, 30) == CommitResult::Failed);
        assert(fs.files == snap && fs.mutations.total() == 0);
    }

    // Scenario 5 & 6: Official audio / sole audio backup probe failure -> preserves ALL candidates!
    {
        FaultyAudioFS afs;
        const auto orig = makeValidAdp(3000u, 0x31u);
        const auto bak  = makeValidAdp(3000u, 0x32u);
        afs.files[audioSlotOfficialPath(AudioSlotId::Bgm1)] = orig;
        afs.files[audioSlotBakPath(AudioSlotId::Bgm1)] = bak;
        afs.failExistsAt = 1;
        afs.failStatAt = 1;
        const auto rep = recoverAllAudioSlots(afs);
        assert(rep.hadIoError || rep.validSlots == 1);
        assert(afs.files.count(audioSlotOfficialPath(AudioSlotId::Bgm1)) == 1);

        // Sole .bak with persistent probe failure -> NEVER deleted!
        FaultyAudioFS afs2;
        afs2.files[audioSlotBakPath(AudioSlotId::Alarm)] = bak;
        afs2.unavailable = true;
        const auto rep2 = recoverAllAudioSlots(afs2);
        assert(rep2.hadIoError);
        assert(afs2.files[audioSlotBakPath(AudioSlotId::Alarm)] == bak);
    }

    // Scenario 7 & 11: Physical photo slot probe / size query fails -> classified as Unknown (NEVER Empty!), never overwritten!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager gm;
        assert(gm.loadAndRecover(fs));
        makeFrame(1, px);
        assert(gm.savePhotoTx(fs, px.data(), 2026, 12, 1) == CommitResult::Success);
        // Fail stat on slot 1 (unreferenced) -> must be classified Unknown, NOT Empty!
        fs.failStatCountdown = 1;
        assert(gm.classifyPhysicalSlot(fs, 1) == PhysicalSlotState::Unknown);
        // Even if stat fails persistently across all slots, savePhotoTx refuses with NoSafeSlot!
        fs.unavailable = true;
        assert(gm.savePhotoTx(fs, px.data(), 2026, 12, 2) == CommitResult::Failed);
    }

    // Scenario 10: Normal clean empty album (all confirmed NotFound) remains writable!
    {
        FaultyGalleryFS emptyFs;
        GalleryIndexManager gm;
        assert(gm.loadAndRecover(emptyFs));
        assert(gm.galleryState() == GalleryState::Empty && gm.canSave());
        makeFrame(1, px);
        assert(gm.savePhotoTx(emptyFs, px.data(), 2026, 12, 30) == CommitResult::Success);
        assert(gm.count() == 1);
    }
}

// ============================================================================
// 3. Section 12 Stress: 2,000 Randomized File-Existence / Probe Faults
// ============================================================================
void testStress2000FileProbeFaults() {
    constexpr uint32_t Seed = 0xB2202000u;
    std::mt19937 rng(Seed);

    FaultyGalleryFS base;
    GalleryIndexManager seed;
    assert(seed.loadAndRecover(base));
    std::vector<uint16_t> px, rd(GalleryFrameBytes / 2u);
    for (uint32_t s = 1; s <= 12; ++s) {
        makeFrame(s, px);
        assert(seed.savePhotoTx(base, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
    }
    const auto goldenGallery = base.files;

    FaultyAudioFS aBase;
    const auto song1 = makeValidAdp(2000u, 0x44u);
    aBase.files[audioSlotBakPath(AudioSlotId::Bgm2)] = song1;

    for (int op = 0; op < 2000; ++op) {
        if ((op & 1) == 0) {
            // Gallery probe fault (mix of POSIX stat/exists errors & boolean exists false!)
            const uint32_t mode = rng() % 4u;
            if (mode == 0) {
                BoolOnlyGalleryFS fs;
                fs.files = goldenGallery;
                const char *target = (rng() & 1u) ? GalleryIndexManager::MetaPathA : GalleryIndexManager::MetaPathB;
                if (rng() & 1u) fs.failExistsOncePath = target;
                else fs.failExistsAlwaysPath = target;
                GalleryIndexManager gm;
                (void)gm.loadAndRecover(fs);
                // Critical invariant: NEVER leaves a stale (<12) album writable!
                if (gm.count() < 12 && gm.canSave()) {
                    std::fprintf(stderr, "B22 STRESS FAIL seed=0x%08X op=%d mode=bool count=%u canSave=1\n",
                                 Seed, op, unsigned(gm.count()));
                    std::abort();
                }
                makeFrame(99, px);
                if (!gm.canSave()) {
                    assert(gm.savePhotoTx(fs, px.data(), 2026, 12, 30) == CommitResult::Failed);
                    assert(fs.files == goldenGallery);
                }
            } else {
                FaultyGalleryFS fs = base;
                fs.mutations.reset();
                if (mode == 1) fs.failExistsCountdown = 1 + int(rng() % 3u);
                else if (mode == 2) fs.failStatCountdown = 1 + int(rng() % 14u);
                else fs.unavailable = true;

                GalleryIndexManager gm;
                (void)gm.loadAndRecover(fs);
                assert(fs.mutations.total() == 0);
                assert(fs.files == goldenGallery);
                if (gm.count() < 12 && gm.canSave()) {
                    std::fprintf(stderr, "B22 STRESS FAIL seed=0x%08X op=%d mode=%u count=%u canSave=1\n",
                                 Seed, op, unsigned(mode), unsigned(gm.count()));
                    std::abort();
                }
            }
        } else {
            // Audio sole-backup probe fault -> NEVER deletes sole valid .bak!
            FaultyAudioFS afs = aBase;
            const uint32_t m = rng() % 4u;
            if (m == 0) afs.failExistsAt = 1 + int(rng() % 3u);
            else if (m == 1) afs.failStatAt = 1 + int(rng() % 3u);
            else if (m == 2) afs.failOpenReadAt = 1;
            else afs.unavailable = true;
            (void)recoverAllAudioSlots(afs);
            afs.clearFaults();
            const bool hasBak = afs.files.count(audioSlotBakPath(AudioSlotId::Bgm2)) &&
                                afs.files[audioSlotBakPath(AudioSlotId::Bgm2)] == song1;
            const bool hasOff = afs.files.count(audioSlotOfficialPath(AudioSlotId::Bgm2)) &&
                                afs.files[audioSlotOfficialPath(AudioSlotId::Bgm2)] == song1;
            if (!hasBak && !hasOff) {
                std::fprintf(stderr, "B22 AUDIO STRESS FAIL seed=0x%08X op=%d m=%u sole audio lost!\n",
                             Seed, op, unsigned(m));
                std::abort();
            }
        }
    }
}

} // namespace

int main() {
    testPosixPathAndErrnoClassification();
    testB22All14ProbeFailureScenarios();
    testStress2000FileProbeFaults();
    std::printf("production_fs_semantics_test: ALL PASS (POSIX stat+errno classifier, live POSIX probe, B22 all 14 scenarios, 2k probe faults)\n");
    return 0;
}
