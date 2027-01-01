#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <random>
#include <string>
#include <vector>
#include "../src/storage_manager.h"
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

// ============================================================================
// Section 9.2: Strict Data-Invariant Validators with Rich Diagnostics
// ============================================================================
void failWithDiagnostics(uint32_t seed, int opIdx, const char *faultLoc, const char *stage,
                         const GalleryIndexManager *beforeGm, const GalleryIndexManager *afterGm,
                         const char *violation) {
    std::fprintf(stderr,
                 "\n[INVARIANT VIOLATION]\n"
                 "  seed       = 0x%08X\n"
                 "  op         = %d\n"
                 "  fault_loc  = %s\n"
                 "  stage      = %s\n"
                 "  before_idx = count=%u gen=%u shots=%u state=%s\n"
                 "  after_idx  = count=%u gen=%u shots=%u state=%s\n"
                 "  violation  = %s\n",
                 seed, opIdx, faultLoc, stage,
                 beforeGm ? unsigned(beforeGm->count()) : 0u,
                 beforeGm ? unsigned(beforeGm->generation()) : 0u,
                 beforeGm ? unsigned(beforeGm->totalShots()) : 0u,
                 beforeGm ? galleryStateAscii(beforeGm->galleryState()) : "NONE",
                 afterGm ? unsigned(afterGm->count()) : 0u,
                 afterGm ? unsigned(afterGm->generation()) : 0u,
                 afterGm ? unsigned(afterGm->totalShots()) : 0u,
                 afterGm ? galleryStateAscii(afterGm->galleryState()) : "NONE",
                 violation);
    std::abort();
}

void assertGalleryInvariants(FaultyGalleryFS &fs, GalleryIndexManager &gm,
                             uint32_t seed, int opIdx, const char *faultLoc, const char *stage,
                             const GalleryIndexManager *beforeGm = nullptr) {
    const uint8_t cnt = gm.count();
    if (cnt > GalleryLogicalCap) {
        failWithDiagnostics(seed, opIdx, faultLoc, stage, beforeGm, &gm, "count > 12");
    }
    bool seenPhys[GalleryPhysicalSlots]{};
    std::vector<uint16_t> rd(GalleryFrameBytes / 2u);
    for (uint8_t k = 0; k < cnt; ++k) {
        const uint8_t p = gm.physicalSlotAt(k);
        if (p >= GalleryPhysicalSlots) {
            failWithDiagnostics(seed, opIdx, faultLoc, stage, beforeGm, &gm, "physical slot out of range");
        }
        if (seenPhys[p]) {
            failWithDiagnostics(seed, opIdx, faultLoc, stage, beforeGm, &gm, "duplicate physical slot");
        }
        seenPhys[p] = true;
        char pth[32];
        formatGallerySlotPath(p, pth);
        size_t sz = 0u;
        if (fs.statFile(pth, sz) != FileCheckResult::Valid || sz != GalleryFrameBytes) {
            failWithDiagnostics(seed, opIdx, faultLoc, stage, beforeGm, &gm, "referenced photo missing or bad size");
        }
        const FileCheckResult lr = gm.loadPhysicalSlotChecked(fs, p, rd.data());
        if (lr != FileCheckResult::Valid) {
            failWithDiagnostics(seed, opIdx, faultLoc, stage, beforeGm, &gm, "referenced photo CRC mismatch");
        }
        const uint32_t diskShot = frameIdFromPixels(rd);
        const uint32_t metaShot = gm.slotShotNum(p);
        if (diskShot != metaShot) {
            failWithDiagnostics(seed, opIdx, faultLoc, stage, beforeGm, &gm, "photo pixel ID != metadata shotNum");
        }
    }
}

void assertAudioHasValidCandidate(FaultyAudioFS &fs, AudioSlotId slot,
                                  const std::vector<uint8_t> &expectA,
                                  const std::vector<uint8_t> *expectB,
                                  uint32_t seed, int opIdx, const char *stage) {
    const char *paths[3] = {
        audioSlotOfficialPath(slot),
        audioSlotBakPath(slot),
        audioSlotTmpPath(slot),
    };
    for (int i = 0; i < 3; ++i) {
        auto it = fs.files.find(paths[i]);
        if (it != fs.files.end()) {
            if (it->second == expectA) return;
            if (expectB && it->second == *expectB) return;
        }
    }
    std::fprintf(stderr,
                 "\n[AUDIO INVARIANT VIOLATION] seed=0x%08X op=%d stage=%s slot=%u: neither old nor new valid audio found!\n",
                 seed, opIdx, stage, unsigned(static_cast<uint8_t>(slot)));
    std::abort();
}

// ============================================================================
// Section 9.3: Systematic Power-Cut Tests at EVERY Persisted Stage
// ============================================================================
void testPowerCutAll14SaveStages() {
    // Test BOTH non-full (3 photos -> 4) AND full 12-photo eviction (12 -> 13)!
    for (int mode = 0; mode < 2; ++mode) {
        const uint32_t initCount = (mode == 0) ? 3u : 12u;
        FaultyGalleryFS base;
        GalleryIndexManager gmBase;
        assert(gmBase.loadAndRecover(base));
        std::vector<uint16_t> px, nextPx;
        for (uint32_t s = 1; s <= initCount; ++s) {
            makeFrame(s, px);
            assert(gmBase.savePhotoTx(base, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        const uint32_t newShot = initCount + 1u;
        makeFrame(newShot, nextPx);

        // Simulate power cut at EVERY single one of the 14 stages in Section 9.3!
        for (int stage = 1; stage <= 14; ++stage) {
            FaultyGalleryFS fs = base;
            GalleryIndexManager gm;
            assert(gm.loadAndRecover(fs));
            const GalleryIndexManager before = gm;

            // Compute what newPhys would be used (same selection as savePhotoTx)
            uint8_t freePhys = GallerySlotNone;
            for (uint8_t p = 0; p < GalleryPhysicalSlots; ++p) {
                bool inCur = false;
                for (uint8_t k = 0; k < gm.count(); ++k) {
                    if (gm.physicalSlotAt(k) == p) inCur = true;
                }
                if (!inCur) { freePhys = p; break; }
            }
            assert(freePhys < GalleryPhysicalSlots);
            char newPath[32];
            formatGallerySlotPath(freePhys, newPath);
            const char *inactiveMeta = gm.isActiveSlotB() ? GalleryIndexManager::MetaPathA : GalleryIndexManager::MetaPathB;
            const uint8_t oldEvictPhys = (initCount == 12u) ? gm.physicalSlotAt(11) : GallerySlotNone;
            char oldEvictPath[32]{};
            if (oldEvictPhys < GalleryPhysicalSlots) formatGallerySlotPath(oldEvictPhys, oldEvictPath);

            switch (stage) {
                case 1: // Before writing candidate photo
                    break;
                case 2: // Half-written candidate photo (power cut mid-write!)
                    fs.failWriteCountdown = 1;
                    fs.truncateNextWrite = true;
                    (void)gm.savePhotoTx(fs, nextPx.data(), 2026, 12, 29);
                    // Also leave a raw half-file directly to simulate sudden power cut before cleanup!
                    fs.files[newPath].assign(reinterpret_cast<const uint8_t *>(nextPx.data()),
                                             reinterpret_cast<const uint8_t *>(nextPx.data()) + GalleryFrameBytes / 2u);
                    break;
                case 3: // Candidate photo fully written, power cut before close/stat
                case 4: // After close, before pixel CRC
                case 5: // Before pixel CRC check
                    fs.files[newPath].assign(reinterpret_cast<const uint8_t *>(nextPx.data()),
                                             reinterpret_cast<const uint8_t *>(nextPx.data()) + GalleryFrameBytes);
                    break;
                case 6: // During/after pixel CRC (CRC read error)
                    fs.failStreamCrcCountdown = 1;
                    assert(gm.savePhotoTx(fs, nextPx.data(), 2026, 12, 29) == CommitResult::Failed);
                    break;
                case 7: // Before writing new A/B metadata (candidate validated on disk, power cut!)
                    fs.files[newPath].assign(reinterpret_cast<const uint8_t *>(nextPx.data()),
                                             reinterpret_cast<const uint8_t *>(nextPx.data()) + GalleryFrameBytes);
                    break;
                case 8: // Half-written new A/B metadata (power cut mid-meta write!)
                    fs.files[newPath].assign(reinterpret_cast<const uint8_t *>(nextPx.data()),
                                             reinterpret_cast<const uint8_t *>(nextPx.data()) + GalleryFrameBytes);
                    fs.files[inactiveMeta].assign(GalleryMetaBytes / 2u, 0xAAu);
                    break;
                case 9: // New A/B metadata written on disk, writeAll returned false
                    fs.writePersistsButFalseCountdown = 2; // 2nd write is meta
                    (void)gm.savePhotoTx(fs, nextPx.data(), 2026, 12, 29);
                    break;
                case 10: // Before meta readback (meta written, persistent readback cut!)
                case 11: // Meta readback failed -> Indeterminate
                    fs.readFailPathSubstr = "meta_";
                    fs.persistentReadFail = true;
                    assert(gm.savePhotoTx(fs, nextPx.data(), 2026, 12, 29) == CommitResult::Indeterminate);
                    break;
                case 12: // After meta readback, before memory update (power cut!)
                case 13: // After meta commit, before evicted oldest photo deleted!
                    fs.failRemove = true;
                    assert(gm.savePhotoTx(fs, nextPx.data(), 2026, 12, 29) == CommitResult::Success);
                    break;
                case 14: // After evicted oldest photo deleted (clean completion!)
                    assert(gm.savePhotoTx(fs, nextPx.data(), 2026, 12, 29) == CommitResult::Success);
                    break;
            }

            // Simulate power-loss reboot: discard ALL in-memory state, reload solely from persisted disk!
            FaultyGalleryFS rbFs = fs.snapshotForReboot();
            GalleryIndexManager rb;
            assert(rb.loadAndRecover(rbFs));
            assertGalleryInvariants(rbFs, rb, 0x9301u + uint32_t(mode), stage, "power_cut_save", "post_reboot", &before);

            // Must cleanly recover EITHER exact pre-save album (initCount, totalShots==initCount)
            // OR exact post-save album (min(12,initCount+1), totalShots==newShot)!
            assert(rb.totalShots() == initCount || rb.totalShots() == newShot);
            if (rb.totalShots() == initCount) {
                assert(rb.count() == initCount);
                assert(rb.logicalPolaroidMeta(0).shotNum == initCount);
                if (initCount == 12u) assert(rb.logicalPolaroidMeta(11).shotNum == 1u);
            } else {
                assert(rb.count() == std::min<uint32_t>(GalleryLogicalCap, newShot));
                assert(rb.logicalPolaroidMeta(0).shotNum == newShot);
            }
            (void)oldEvictPath;
        }
    }
}

void testPowerCutAll7DeleteStages() {
    FaultyGalleryFS base;
    GalleryIndexManager gmBase;
    assert(gmBase.loadAndRecover(base));
    std::vector<uint16_t> px;
    for (uint32_t s = 1; s <= 5; ++s) {
        makeFrame(s, px);
        assert(gmBase.savePhotoTx(base, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
    }

    for (int stage = 1; stage <= 7; ++stage) {
        FaultyGalleryFS fs = base;
        GalleryIndexManager gm;
        assert(gm.loadAndRecover(fs));
        const GalleryIndexManager before = gm;
        const char *inactiveMeta = gm.isActiveSlotB() ? GalleryIndexManager::MetaPathA : GalleryIndexManager::MetaPathB;

        switch (stage) {
            case 1: // Before generating new index
                break;
            case 2: // Mid-write of new A/B metadata (truncated on disk!)
                fs.files[inactiveMeta].assign(GalleryMetaBytes / 2u, 0x55u);
                break;
            case 3: // New metadata written on disk, writeAll returned false
                fs.writePersistsButFalseCountdown = 1;
                assert(gm.deletePhotoTx(fs, 2) == CommitResult::Success);
                break;
            case 4: // Before readback (1x transient readback fail -> retry succeeds!)
                fs.failReadCountdown = 1;
                assert(gm.deletePhotoTx(fs, 2) == CommitResult::Success);
                break;
            case 5: // Persistent readback failure -> Indeterminate!
                fs.readFailPathSubstr = "meta_";
                fs.persistentReadFail = true;
                assert(gm.deletePhotoTx(fs, 2) == CommitResult::Indeterminate);
                break;
            case 6: // After commit, before old photo removed (power cut / remove failed)
                fs.failRemove = true;
                assert(gm.deletePhotoTx(fs, 2) == CommitResult::Success);
                break;
            case 7: // After old photo removed (normal completion)
                assert(gm.deletePhotoTx(fs, 2) == CommitResult::Success);
                break;
        }

        FaultyGalleryFS rbFs = fs.snapshotForReboot();
        GalleryIndexManager rb;
        assert(rb.loadAndRecover(rbFs));
        assertGalleryInvariants(rbFs, rb, 0x9302u, stage, "power_cut_delete", "post_reboot", &before);
        // Must recover EITHER exact 5 original photos OR exact 4 remaining photos (shot #3 deleted)!
        assert(rb.count() == 5u || rb.count() == 4u);
    }
}

void testPowerCutAll12AudioReplaceStagesAndDoubleCrash() {
    const auto oldAu = makeValidAdp(4000u, 0x11u);
    const auto newAu = makeValidAdp(5000u, 0x99u);
    const AudioSlotId slot = AudioSlotId::Bgm1;
    const char *offP = audioSlotOfficialPath(slot);
    const char *bakP = audioSlotBakPath(slot);
    const char *tmpP = audioSlotTmpPath(slot);

    for (int stage = 1; stage <= 12; ++stage) {
        FaultyAudioFS fs;
        fs.files[offP] = oldAu;

        switch (stage) {
            case 1: // Created empty .tmp, power cut!
                fs.files[tmpP].clear();
                break;
            case 2: // Half-written .tmp, power cut!
                fs.files[tmpP].assign(newAu.begin(), newAu.begin() + newAu.size() / 2u);
                break;
            case 3: // Complete .tmp written (before verify), power cut!
            case 4: // After .tmp verify, before .adp -> .bak, power cut!
            case 5: // Right before .adp -> .bak
                fs.files[tmpP] = newAu;
                break;
            case 6: // Right AFTER .adp -> .bak (no .adp on disk!), power cut!
            case 7: // Right before .tmp -> .adp, power cut!
                fs.files.erase(offP);
                fs.files[bakP] = oldAu;
                fs.files[tmpP] = newAu;
                break;
            case 8: // Right AFTER .tmp -> .adp (both .adp=new & .bak=old exist!), power cut!
            case 9: // Before official verify, power cut!
            case 10: // After official verify, before deleting .bak, power cut!
            case 11: // Right before deleting .bak, power cut!
                fs.files[offP] = newAu;
                fs.files[bakP] = oldAu;
                break;
            case 12: // After deleting .bak (complete!)
                fs.files[offP] = newAu;
                break;
        }

        // Single-crash reboot recovery:
        {
            FaultyAudioFS rb1 = fs.snapshotForReboot();
            const auto rep = recoverAllAudioSlots(rb1);
            assert(rep.validSlots == 1);
            assert(!rb1.hasOpenHandles());
            const auto &finalData = rb1.files[offP];
            assert(finalData == oldAu || finalData == newAu);
            assert(!rb1.exists(bakP) && !rb1.exists(tmpP));
        }

        // DOUBLE POWER-CUT: Crash #2 DURING recovery itself (rename fails / rename-happened-false / read I/O / remove fail),
        // followed by Reboot #2 and final recovery!
        for (int crash2 = 0; crash2 < 4; ++crash2) {
            FaultyAudioFS rb1 = fs.snapshotForReboot();
            if (crash2 == 0) rb1.failRenameAt = 1;
            else if (crash2 == 1) rb1.renameHappensButFalseAt = 1;
            else if (crash2 == 2) rb1.failReadAt = 1;
            else rb1.failRemoveAt = 1;

            (void)recoverAllAudioSlots(rb1);
            assert(!rb1.hasOpenHandles());
            assertAudioHasValidCandidate(rb1, slot, oldAu, &newAu, 0x9303u, stage * 10 + crash2, "mid_double_crash");

            // Reboot #2 with clean disk -> MUST recover exact oldAu OR exact newAu!
            FaultyAudioFS rb2 = rb1.snapshotForReboot();
            const auto rep2 = recoverAllAudioSlots(rb2);
            assert(rep2.validSlots == 1);
            assert(rb2.files[offP] == oldAu || rb2.files[offP] == newAu);
            assert(!rb2.exists(bakP) && !rb2.exists(tmpP));
        }
    }
}

// ============================================================================
// Section 9.4 Stress Test #1: 2,000 Gallery Commit-Stage Random Faults (real 153,600 B!)
// ============================================================================
void testStress2000GalleryCommitFaults() {
    constexpr uint32_t Seed = 0x43910001u;
    std::mt19937 rng(Seed);
    FaultyGalleryFS fs;
    GalleryIndexManager gm;
    assert(gm.loadAndRecover(fs));

    std::vector<uint16_t> px;
    uint32_t nextShot = 0;
    // Seed 5 initial photos
    for (int i = 0; i < 5; ++i) {
        ++nextShot;
        makeFrame(nextShot, px);
        assert(gm.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(i + 1)) == CommitResult::Success);
    }

    int indetObserved = 0;
    int corruptCrcCaught = 0;

    for (int op = 0; op < 2000; ++op) {
        const GalleryIndexManager before = gm;
        const bool doDelete = (gm.count() > 2u) && ((rng() % 3u) == 0u);
        const uint32_t faultKind = rng() % 10u;

        const char *faultName = "none";
        if (faultKind == 1) { fs.failWriteCountdown = 1; fs.truncateNextWrite = (rng() & 1u) != 0u; faultName = "write1_fail"; }
        else if (faultKind == 2) { fs.failWriteCountdown = 2; fs.truncateNextWrite = true; faultName = "write2_trunc"; }
        else if (faultKind == 3) { fs.corruptWriteByteCountdown = 1; faultName = "b15_corrupt_byte"; }
        else if (faultKind == 4) { fs.failReadCountdown = 1; faultName = "transient_readback"; }
        else if (faultKind == 5) { fs.readFailPathSubstr = "meta_"; fs.persistentReadFail = true; faultName = "persistent_readback"; }
        else if (faultKind == 6) { fs.writePersistsButFalseCountdown = doDelete ? 1 : 2; faultName = "write_persists_false"; }
        else if (faultKind == 7) { fs.failRemove = true; faultName = "remove_fail"; }
        else if (faultKind == 8) { fs.removeHappensButFalseCountdown = 1; faultName = "remove_happens_false"; }
        else if (faultKind == 9) { fs.failStreamCrcCountdown = 1; faultName = "stream_crc_io"; }

        CommitResult cr = CommitResult::Failed;
        if (doDelete) {
            const uint8_t idx = uint8_t(rng() % gm.count());
            cr = gm.deletePhotoTx(fs, idx);
        } else {
            const uint32_t expectedShot = gm.totalShots() + 1u;
            makeFrame(expectedShot, px);
            cr = gm.savePhotoTx(fs, px.data(), 2026, 12, uint8_t((expectedShot % 28u) + 1u));
            if (faultKind == 3 && cr == CommitResult::Failed) ++corruptCrcCaught;
        }
        if (cr == CommitResult::Indeterminate) ++indetObserved;

        fs.clearFaults();

        // Always verify post-reboot recovery & exact agreement with CommitResult!
        FaultyGalleryFS rbFs = fs.snapshotForReboot();
        GalleryIndexManager rb;
        if (!rb.loadAndRecover(rbFs)) {
            failWithDiagnostics(Seed, op, faultName, "reboot_load_failed", &before, &rb, "loadAndRecover returned false");
        }
        assertGalleryInvariants(rbFs, rb, Seed, op, faultName, "stress_2000", &before);

        if (cr == CommitResult::Success) {
            if (rb.generation() != gm.generation() || rb.count() != gm.count()) {
                failWithDiagnostics(Seed, op, faultName, "success_mismatch", &gm, &rb, "Success result disagreed with reboot");
            }
        } else if (cr == CommitResult::Failed) {
            if (rb.generation() != before.generation() || rb.count() != before.count()) {
                failWithDiagnostics(Seed, op, faultName, "failed_mismatch", &before, &rb, "Failed result disagreed with reboot");
            }
        }
        // Adopt reconciled post-reboot state for continuous stress progression
        fs = rbFs;
        gm = rb;
    }
    assert(indetObserved > 50);
    assert(corruptCrcCaught > 50);
}

// ============================================================================
// Section 9.4 Stress Test #2: 1,000 Transient Index Read Failures
// ============================================================================
void testStress1000TransientIndexReads() {
    constexpr uint32_t Seed = 0x43910002u;
    std::mt19937 rng(Seed);
    FaultyGalleryFS base;
    GalleryIndexManager gm;
    assert(gm.loadAndRecover(base));
    std::vector<uint16_t> px;
    for (uint32_t s = 1; s <= 6; ++s) {
        makeFrame(s, px);
        assert(gm.savePhotoTx(base, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
    }
    const auto goldenFiles = base.files;
    base.mutations.reset();

    for (int i = 0; i < 1000; ++i) {
        FaultyGalleryFS fs = base;
        const uint32_t fMode = rng() % 5u;
        if (fMode == 0) fs.failReadCountdown = 1 + int(rng() % 3u);
        else if (fMode == 1) { fs.readFailPathSubstr = GalleryIndexManager::MetaPathA; fs.persistentReadFail = true; }
        else if (fMode == 2) { fs.readFailPathSubstr = GalleryIndexManager::MetaPathB; fs.persistentReadFail = true; }
        else if (fMode == 3) fs.failExistsCountdown = 1 + int(rng() % 2u);
        else fs.failStatCountdown = 1 + int(rng() % 6u);

        GalleryIndexManager boot1;
        (void)boot1.loadAndRecover(fs);
        // CRITICAL: Boot recovery NEVER mutates or deletes ANY file on disk!
        assert(fs.files == goldenFiles);
        assert(fs.mutations.total() == 0);

        // Next healthy boot MUST recover all 6 photos byte-for-byte!
        FaultyGalleryFS cleanFs = fs.snapshotForReboot();
        GalleryIndexManager boot2;
        assert(boot2.loadAndRecover(cleanFs));
        assert(boot2.count() == 6 && boot2.totalShots() == 6);
        if ((i % 100) == 0) {
            assertGalleryInvariants(cleanFs, boot2, Seed, i, "transient_read", "reboot_verify");
        }
    }
}

// ============================================================================
// Section 9.4 Stress Test #3: 1,000 Dual-Index Corrupt & Degraded Recoveries
// ============================================================================
void testStress1000DualCorruptAndDegradedRecoveries() {
    constexpr uint32_t Seed = 0x43910003u;
    std::mt19937 rng(Seed);
    FaultyGalleryFS base;
    GalleryIndexManager gm;
    assert(gm.loadAndRecover(base));
    std::vector<uint16_t> px;
    for (uint32_t s = 1; s <= 4; ++s) {
        makeFrame(s, px);
        assert(gm.savePhotoTx(base, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
    }
    makeFrame(999, px);

    for (int i = 0; i < 1000; ++i) {
        FaultyGalleryFS fs = base;
        const uint32_t kind = rng() % 4u;
        if (kind == 0) {
            // Random bit-flips in BOTH A and B metadata!
            fs.files[GalleryIndexManager::MetaPathA][rng() % GalleryMetaBytes] ^= uint8_t(1u << (rng() % 8u));
            fs.files[GalleryIndexManager::MetaPathB][rng() % GalleryMetaBytes] ^= uint8_t(1u << (rng() % 8u));
        } else if (kind == 1) {
            // Truncate BOTH A and B metadata
            fs.files[GalleryIndexManager::MetaPathA].resize(rng() % GalleryMetaBytes);
            fs.files[GalleryIndexManager::MetaPathB].resize(rng() % GalleryMetaBytes);
        } else if (kind == 2) {
            // Erase BOTH A and B metadata while s0..s3.raw remain! (B13 Scenario B!)
            fs.files.erase(GalleryIndexManager::MetaPathA);
            fs.files.erase(GalleryIndexManager::MetaPathB);
        } else {
            // Corrupt one + persistent read fail on the other!
            fs.files[GalleryIndexManager::MetaPathA].clear();
            fs.readFailPathSubstr = GalleryIndexManager::MetaPathB;
            fs.persistentReadFail = true;
        }
        const auto snapshotBefore = fs.files;
        fs.mutations.reset();

        GalleryIndexManager boot;
        assert(!boot.loadAndRecover(fs));
        assert(!boot.canSave() && !boot.canDelete());
        assert(boot.savePhotoTx(fs, px.data(), 2026, 12, 29) == CommitResult::Failed);
        assert(boot.deletePhotoTx(fs, 0) == CommitResult::Failed);
        assert(fs.files == snapshotBefore);
        assert(fs.mutations.total() == 0);
    }
}

// ============================================================================
// Section 9.4 Stress Test #4, #5, #6:
// - 2,000 Audio Replace Random Faults
// - 1,000 Audio Crash-During-Recovery Double Faults
// - 1,000 Continuous Idempotent Recoveries
// ============================================================================
void testStressAudio2000Replace1000DoubleCrash1000Idempotent() {
    constexpr uint32_t Seed = 0x43910004u;
    std::mt19937 rng(Seed);
    const char *slotNames[5] = {"bgm", "bgm2", "bgm3", "alarm", "greet"};
    FaultyAudioFS fs;
    std::vector<uint8_t> oracle[5];
    for (int s = 0; s < 5; ++s) {
        oracle[s] = makeValidAdp(1000u + uint32_t(s) * 200u, uint8_t(0x20 + s), s != 4);
        fs.files[audioSlotOfficialPath(static_cast<AudioSlotId>(s))] = oracle[s];
    }

    // 2,000 randomized audio replaces with comprehensive Section 9.1 faults!
    for (int op = 0; op < 2000; ++op) {
        const int sIdx = int(rng() % 5u);
        const auto sid = static_cast<AudioSlotId>(sIdx);
        const auto prev = oracle[sIdx];
        const auto cand = makeValidAdp(1200u + (rng() % 2000u), uint8_t((op * 7 + sIdx) & 0xFF), sid != AudioSlotId::Greet);

        const uint32_t fk = rng() % 12u;
        if (fk == 1) fs.failOpenWriteAt = 1;
        else if (fk == 2) { fs.failWriteAt = 1 + int(rng() % 3u); fs.partialNextWrite = true; }
        else if (fk == 3) fs.failCloseWriteAt = 1;
        else if (fk == 4) fs.closePersistsButFalseAt = 1;
        else if (fk == 5) fs.failRenameAt = 1 + int(rng() % 2u);
        else if (fk == 6) fs.renameHappensButFalseAt = 1 + int(rng() % 2u);
        else if (fk == 7) fs.failRemoveAt = 1;
        else if (fk == 8) fs.removeHappensButFalseAt = 1;
        else if (fk == 9) fs.failReadAt = 1 + int(rng() % 2u);
        else if (fk == 10) fs.corruptWrittenByteAt = 1;
        else if (fk == 11) { fs.readFailPathSubstr = audioSlotOfficialPath(sid); fs.persistentReadFail = true; }

        AudioUploadSession sess;
        bool wroteAll = sess.begin(fs, StorageState::Ready, false, slotNames[sIdx], cand.size());
        if (wroteAll) {
            const size_t chunk = 64u + (rng() % 512u);
            for (size_t pos = 0; pos < cand.size(); pos += chunk) {
                if (!sess.writeChunk(cand.data() + pos, std::min(chunk, cand.size() - pos))) {
                    wroteAll = false;
                    break;
                }
            }
        }
        CommitResult cr = CommitResult::Failed;
        if (wroteAll) cr = sess.commitEx();
        assert(!fs.hasOpenHandles());
        fs.clearFaults();

        // Check valid candidate exists BEFORE reboot!
        assertAudioHasValidCandidate(fs, sid, prev, &cand, Seed, op, "pre_reboot_audio");

        // Reboot + recover!
        FaultyAudioFS rb = fs.snapshotForReboot();
        const auto rep = recoverAllAudioSlots(rb);
        assert(rep.validSlots == 5);
        assert(!rb.hasOpenHandles());

        const auto &cur = rb.files[audioSlotOfficialPath(sid)];
        if (cr == CommitResult::Success) {
            assert(cur == cand);
        } else if (cr == CommitResult::Failed) {
            assert(cur == prev);
        } else {
            assert(cur == prev || cur == cand);
        }
        oracle[sIdx] = cur;
        // All other 4 slots MUST remain 100% untouched!
        for (int other = 0; other < 5; ++other) {
            assert(rb.files[audioSlotOfficialPath(static_cast<AudioSlotId>(other))] == oracle[other]);
        }
        fs = rb;
    }

    // 1,000 audio crash-during-recovery double-faults!
    for (int i = 0; i < 1000; ++i) {
        const int sIdx = int(rng() % 5u);
        const auto sid = static_cast<AudioSlotId>(sIdx);
        const auto oldGood = oracle[sIdx];
        const auto newCand = makeValidAdp(1500u + (rng() % 1000u), uint8_t(i & 0xFF), sid != AudioSlotId::Greet);

        FaultyAudioFS fs2 = fs.snapshotForReboot();
        // Inject first crash state (mid-replace!)
        const uint32_t c1 = rng() % 3u;
        if (c1 == 0) {
            // Only .bak exists (official missing)
            fs2.files.erase(audioSlotOfficialPath(sid));
            fs2.files[audioSlotBakPath(sid)] = oldGood;
        } else if (c1 == 1) {
            // .bak + .tmp exist (official missing)
            fs2.files.erase(audioSlotOfficialPath(sid));
            fs2.files[audioSlotBakPath(sid)] = oldGood;
            fs2.files[audioSlotTmpPath(sid)] = newCand;
        } else {
            // .adp=newCand + .bak=oldGood
            fs2.files[audioSlotOfficialPath(sid)] = newCand;
            fs2.files[audioSlotBakPath(sid)] = oldGood;
        }

        // Inject second crash DURING recovery!
        const uint32_t c2 = rng() % 6u;
        if (c2 == 0) fs2.failRenameAt = 1;
        else if (c2 == 1) fs2.renameHappensButFalseAt = 1;
        else if (c2 == 2) fs2.failReadAt = 1;
        else if (c2 == 3) fs2.failRemoveAt = 1;
        else if (c2 == 4) fs2.failExistsAt = 1;
        else fs2.unavailable = true;

        (void)recoverAllAudioSlots(fs2);
        assert(!fs2.hasOpenHandles());
        fs2.clearFaults();
        assertAudioHasValidCandidate(fs2, sid, oldGood, &newCand, Seed, i, "double_crash_mid");

        // Second reboot -> MUST recover cleanly!
        FaultyAudioFS rb2 = fs2.snapshotForReboot();
        const auto rep2 = recoverAllAudioSlots(rb2);
        assert(rep2.validSlots == 5);
        const auto &finalBytes = rb2.files[audioSlotOfficialPath(sid)];
        assert(finalBytes == oldGood || finalBytes == newCand);
    }

    // 1,000 continuous idempotent recoveries (Audio + Gallery)!
    {
        FaultyGalleryFS gfs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(gfs));
        std::vector<uint16_t> px;
        for (uint32_t s = 1; s <= 3; ++s) {
            makeFrame(s, px);
            assert(g.savePhotoTx(gfs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        const auto gSnap = gfs.files;
        const auto aSnap = fs.files;
        for (int k = 0; k < 1000; ++k) {
            const auto rep = recoverAllAudioSlots(fs);
            assert(rep.validSlots == 5 && rep.failedRecoveries == 0);
            assert(fs.files == aSnap);

            GalleryIndexManager gr;
            assert(gr.loadAndRecover(gfs));
            assert(gr.count() == 3 && gr.totalShots() == 3);
            assert(gfs.files == gSnap);
        }
    }
}

} // namespace

int main() {
    testPowerCutAll14SaveStages();
    testPowerCutAll7DeleteStages();
    testPowerCutAll12AudioReplaceStagesAndDoubleCrash();
    testStress2000GalleryCommitFaults();
    testStress1000TransientIndexReads();
    testStress1000DualCorruptAndDegradedRecoveries();
    testStressAudio2000Replace1000DoubleCrash1000Idempotent();
    std::printf("transaction_recovery_test: ALL PASS (14+7+12 power-cut stages, double-crash, 2k gallery faults, 1k transient reads, 1k dual-corrupt, 2k audio faults, 1k double-crash audio, 1k idempotent)\n");
    return 0;
}
