#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <map>
#include <random>
#include <set>
#include <vector>
#include "../src/gallery_index.h"
#include "../src/gallery_recovery.h"
#include "support/faulty_gallery_fs.h"

using namespace aquarium;
using aquarium_test::FaultyGalleryFS;
using aquarium_test::makeFrame;
using aquarium_test::frameIdFromPixels;

namespace {

// ============================================================================
// 1. B27 All 20 Deletion & Anti-Resurrection Scenarios (Section 7.7)
// ============================================================================
void testB27All20DeleteAntiResurrectionScenarios() {
    std::vector<uint16_t> px, rd(GalleryFrameBytes / 2u);

    auto makeAlbum = [&](FaultyGalleryFS &fs, GalleryIndexManager &gm, uint32_t n) {
        assert(gm.loadAndRecover(fs));
        for (uint32_t s = 1u; s <= n; ++s) {
            makeFrame(s, px);
            assert(gm.savePhotoTx(fs, px.data(), 2026, 12, uint8_t((s % 28u) + 1u)) == CommitResult::Success);
        }
    };

    // Scenarios 1–5: Normal delete, newest, oldest, middle, last photo!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        makeAlbum(fs, g, 5u);
        assert(g.deletePhotoTx(fs, 0) == CommitResult::Success && g.count() == 4); // newest (#5)
        assert(g.deletePhotoTx(fs, 3) == CommitResult::Success && g.count() == 3); // oldest (#1)
        assert(g.deletePhotoTx(fs, 1) == CommitResult::Success && g.count() == 2); // middle (#3)
        assert(g.deletePhotoTx(fs, 0) == CommitResult::Success && g.count() == 1);
        assert(g.deletePhotoTx(fs, 0) == CommitResult::Success && g.count() == 0); // last!
        assert(g.galleryState() == GalleryState::Empty && g.deleteCleanupPendingMask() == 0u);
        // Empty album can save again cleanly!
        makeFrame(6u, px);
        assert(g.savePhotoTx(fs, px.data(), 2026, 12, 6) == CommitResult::Success && g.count() == 1);
    }

    // Scenarios 6–8: Physical remove fail, remove-happens-but-false, delete-tx write fail!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        makeAlbum(fs, g, 4u);

        // Scenario 8: delete record write fails cleanly -> photo preserved!
        fs.failWriteCountdown = 1;
        assert(g.deletePhotoTx(fs, 0) == CommitResult::Failed);
        assert(g.count() == 4);
        fs.clearFaults();

        // Scenario 7: remove happens on disk but returns false -> probe confirms gone, tombstone cleaned!
        fs.removeHappensButFalseCountdown = 1;
        assert(g.deletePhotoTx(fs, 0) == CommitResult::Success && g.count() == 3);
        fs.clearFaults();

        // Scenario 6: physical remove fails -> logical delete succeeds, tombstone preserved!
        fs.failRemove = true;
        uint8_t rmPhys = GallerySlotNone;
        assert(g.deletePhotoTx(fs, 0, &rmPhys) == CommitResult::Success && g.count() == 2);
        assert(g.deleteCleanupPendingMask() == uint16_t(1u << rmPhys));
        fs.clearFaults();
    }

    // Scenarios 9–14: Delete commit + latest meta CRC corrupt / completely missing / backup fallback /
    // double crash / recoverOrphanPhotosTx MUST NOT resurrect deleted photo!
    for (int variant = 0; variant < 3; ++variant) {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        makeAlbum(fs, g, 14u); // Reuses physical slots -> photo #14 in phys 0!
        const uint8_t delPhys = g.physicalSlotAt(0);
        fs.failRemove = true;
        assert(g.deletePhotoTx(fs, 0) == CommitResult::Success);
        fs.failRemove = false;

        const char *latestMeta = g.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
        if (variant == 0) fs.files[latestMeta][0] ^= 0xFFu; // Latest CRC corrupt!
        else if (variant == 1) fs.files.erase(latestMeta);  // Latest completely missing!
        else fs.files[latestMeta].resize(16u);              // Latest truncated!

        // Reboot #1 in InspectOnly first -> ZERO writes, yet deleted photo #14 STILL filtered out & unrecoverable!
        {
            FaultyGalleryFS roFs = fs.snapshotForReboot();
            roFs.readOnlyMode = true;
            GalleryIndexManager ro;
            assert(ro.loadAndRecover(roFs, RecoveryMode::InspectOnly));
            assert(ro.count() == 11u);
            for (uint8_t k = 0u; k < ro.count(); ++k) {
                assert(ro.logicalPolaroidMeta(k).shotNum != 14u);
                assert(ro.loadLogicalPhotoVerified(roFs, k, rd.data()) && frameIdFromPixels(rd) != 14u);
            }
            RecoveryInventory inv{};
            scanRecoveryCandidates(ro, roFs, inv);
            assert(inv.count == 0u); // Deleted photo NEVER shown in recovery inventory!
        }

        // Reboot #1 in RepairAllowed -> filters out #14, cleans leftover s0.raw + del_s0.bin!
        FaultyGalleryFS rbFs = fs.snapshotForReboot();
        GalleryIndexManager rb;
        assert(rb.loadAndRecover(rbFs));
        assert(rb.count() == 11u);
        assert(rb.orphanPhotoFileCount() == 0u);
        assert(rb.corruptPhotoCount() == 0u);
        for (uint8_t k = 0u; k < rb.count(); ++k) {
            assert(rb.logicalPolaroidMeta(k).shotNum != 14u);
            assert(rb.loadLogicalPhotoVerified(rbFs, k, rd.data()) && frameIdFromPixels(rd) != 14u);
        }
        // Attempting recoverOrphanPhotosTx or recoverSingleOrphanPhotoTx MUST NOT resurrect #14!
        assert(rb.recoverOrphanPhotosTx(rbFs) == CommitResult::Failed);
        assert(rb.recoverSingleOrphanPhotoTx(rbFs, delPhys) == CommitResult::Failed);

        // Scenarios 18: 10 consecutive reboots -> photo #14 stays deleted forever!
        for (int r = 0; r < 10; ++r) {
            rbFs = rbFs.snapshotForReboot();
            GalleryIndexManager rbN;
            assert(rbN.loadAndRecover(rbFs));
            assert(rbN.count() == 11u);
            assert(rbN.logicalPolaroidMeta(0).shotNum == 13u);
        }
    }

    // Scenarios 15–17 (Special Section 7.7 Verification!):
    // Delete photo A -> reuse physical slot for IDENTICAL-PIXEL photo B -> abnormal crash -> reboot ->
    // Photo A MUST NOT resurrect, Photo B MUST NOT be deleted by Photo A's delete record!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        makeFrame(5555u, px); // Photo A & Photo B share 100% IDENTICAL pixels!
        assert(g.savePhotoTx(fs, px.data(), 2026, 12, 1) == CommitResult::Success); // shot #1 in slot 0
        makeFrame(2222u, rd);
        assert(g.savePhotoTx(fs, rd.data(), 2026, 12, 2) == CommitResult::Success); // shot #2 in slot 1

        // Delete Photo A (logical index 1 -> slot 0, shot #1) with failed physical cleanup!
        fs.failRemove = true;
        uint8_t slotA = GallerySlotNone;
        assert(g.deletePhotoTx(fs, 1, &slotA) == CommitResult::Success);
        assert(slotA == 0u);
        fs.failRemove = false;

        // Save Photo B (IDENTICAL pixels 5555u!) into slot 0 (or force slot 0 reuse after filling slots 2..12)!
        for (uint32_t k = 3u; k <= 14u; ++k) {
            makeFrame(k == 14u ? 5555u : (3000u + k), px);
            assert(g.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(k)) == CommitResult::Success);
        }
        // Confirm Photo B (shot #14, pixels 5555u) is active & intact!
        assert(g.logicalPolaroidMeta(0).shotNum == 14u);
        const uint8_t slotB = g.physicalSlotAt(0);
        // Even if a stale copy of Photo A's old delete tombstone were somehow left on disk for slotB:
        if (slotB == slotA) {
            GalleryDeleteRecord staleA{};
            staleA.physicalSlot = slotA;
            staleA.shotNumber = 1u;
            staleA.slotGeneration = 2u;
            staleA.targetGalleryGen = 3u;
            staleA.pixelCrc = galleryCrc32Bytes(px.data(), GalleryFrameBytes);
            staleA.flags = GalleryDeleteFlagHasCrc;
            uint8_t rawDel[GalleryDeleteBytes]{};
            serializeGalleryDeleteRecord(staleA, rawDel);
            char delP[32];
            formatGalleryDeletePath(slotA, delP);
            fs.files[delP].assign(rawDel, rawDel + GalleryDeleteBytes);
        }
        FaultyGalleryFS rbFs = fs.snapshotForReboot();
        GalleryIndexManager rb;
        assert(rb.loadAndRecover(rbFs));
        assert(rb.count() == 12u);
        assert(rb.logicalPolaroidMeta(0).shotNum == 14u);
        assert(rb.loadLogicalPhotoVerified(rbFs, 0, rd.data()) && frameIdFromPixels(rd) == 5555u);
    }

    // Scenarios 19–20: LowSpace delete & repeated delete clicks during Indeterminate!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        makeAlbum(fs, g, 3u);
        fs.capacityBytes = fs.usedTotal() + GalleryMetaBytes + GalleryIndexManager::DeleteMetaHeadroomBytes; // Exact minimum headroom!
        assert(g.deletePhotoTx(fs, 0) == CommitResult::Success && g.count() == 2);

        fs.capacityBytes = 8u * 1024u * 1024u;
        fs.readFailPathSubstr = "meta_";
        fs.persistentReadFail = true;
        assert(g.deletePhotoTx(fs, 0) == CommitResult::Indeterminate);
        // Repeated delete click while Indeterminate MUST be blocked!
        assert(g.deletePhotoTx(fs, 0) == CommitResult::Failed);
        assert(!g.canDelete() && !g.canSave());
    }
}

// ============================================================================
// 2. Section 12.4 Stress:
//    - 1,000 Delete Anti-Resurrection Trials
//    - 10,000 Random Save/Delete/Read Reference-Model Trials
// ============================================================================
void testB27And10kRandomSaveDeleteReadStress() {
    constexpr uint32_t Seed = 0x4393B270u;
    std::mt19937 rng(Seed);
    std::vector<uint16_t> px, rd(GalleryFrameBytes / 2u);

    // A. 1,000 Delete Anti-Resurrection Trials (with failRemove + corrupt/missing latest meta!)
    {
        FaultyGalleryFS base;
        GalleryIndexManager seed;
        assert(seed.loadAndRecover(base));
        for (uint32_t s = 1u; s <= 14u; ++s) {
            makeFrame(s, px);
            assert(seed.savePhotoTx(base, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        for (int i = 0; i < 1000; ++i) {
            FaultyGalleryFS fs = base;
            GalleryIndexManager gm = seed;
            const uint8_t delIdx = uint8_t(rng() % gm.count());
            const uint32_t delShot = gm.logicalPolaroidMeta(delIdx).shotNum;
            fs.failRemove = true;
            assert(gm.deletePhotoTx(fs, delIdx) == CommitResult::Success);
            fs.failRemove = false;
            const char *lm = gm.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
            if (i & 1) fs.files.erase(lm);
            else fs.files[lm][rng() % GalleryMetaBytes] ^= uint8_t(1u << (rng() % 8u));

            FaultyGalleryFS rbFs = fs.snapshotForReboot();
            GalleryIndexManager rb;
            assert(rb.loadAndRecover(rbFs));
            assert(rb.count() == 11u);
            for (uint8_t k = 0u; k < rb.count(); ++k) {
                assert(rb.logicalPolaroidMeta(k).shotNum != delShot);
            }
        }
    }

    // B. 10,000 Random Save / Delete / Read Operations (fast in-memory CRC verification + periodic full reboot!)
    {
        FaultyGalleryFS fs;
        GalleryIndexManager gm;
        assert(gm.loadAndRecover(fs));
        std::deque<uint32_t> expectedOrder;
        std::set<uint32_t> deletedShots;
        uint32_t nextId = 0u;

        // Pre-build 32 distinct valid 153.6 KB frames to keep 10,000 ops crisp under ASan!
        std::vector<std::vector<uint16_t>> pool(32);
        for (uint32_t k = 0; k < 32u; ++k) makeFrame(10000u + k, pool[k]);

        for (int step = 0; step < 10000; ++step) {
            const uint32_t r = rng() % 10u;
            if (r < 5u) {
                // Save
                const uint32_t id = ++nextId;
                const auto &frameRef = pool[id % 32u];
                assert(gm.savePhotoTx(fs, frameRef.data(), 2026, 12, uint8_t((id % 28u) + 1u)) == CommitResult::Success);
                expectedOrder.push_front(id);
                while (expectedOrder.size() > GalleryLogicalCap) expectedOrder.pop_back();
            } else if (r < 8u && gm.count() > 0u) {
                // Delete random logical slot
                const uint8_t idx = uint8_t(rng() % gm.count());
                const uint32_t dropped = expectedOrder[idx];
                assert(gm.deletePhotoTx(fs, idx) == CommitResult::Success);
                expectedOrder.erase(expectedOrder.begin() + idx);
                deletedShots.insert(dropped);
            } else if (gm.count() > 0u) {
                // Verified read
                const uint8_t idx = uint8_t(rng() % gm.count());
                assert(gm.loadLogicalPhotoVerified(fs, idx, rd.data()));
                assert(frameIdFromPixels(rd) == 10000u + (expectedOrder[idx] % 32u));
            }
            assert(gm.count() == expectedOrder.size());
            if ((step % 500) == 499) {
                FaultyGalleryFS rbFs = fs.snapshotForReboot();
                GalleryIndexManager rb;
                assert(rb.loadAndRecover(rbFs));
                assert(rb.count() == expectedOrder.size());
                for (uint8_t k = 0u; k < rb.count(); ++k) {
                    const uint32_t sh = rb.logicalPolaroidMeta(k).shotNum;
                    assert(sh == expectedOrder[k]);
                    assert(!deletedShots.count(sh));
                }
                fs = rbFs;
                gm = rb;
            }
        }
    }
}

} // namespace

int main() {
    testB27All20DeleteAntiResurrectionScenarios();
    testB27And10kRandomSaveDeleteReadStress();
    std::printf("gallery_delete_recovery_test: ALL PASS (B27 all 20 scenarios, identical-pixel reuse, 1k anti-resurrection, 10k save/delete/read)\n");
    return 0;
}
