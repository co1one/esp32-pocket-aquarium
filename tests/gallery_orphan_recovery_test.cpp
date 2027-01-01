#include <cassert>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>
#include "../src/gallery_index.h"
#include "../src/gallery_recovery.h"
#include "../src/diagnostics.h"
#include "support/faulty_gallery_fs.h"

using namespace aquarium;
using aquarium_test::FaultyGalleryFS;
using aquarium_test::makeFrame;
using aquarium_test::frameIdFromPixels;

namespace {

// ============================================================================
// 1. B28: Damaged Photo Count Deduplication + 10,000 Repeated Reads Stress!
// ============================================================================
void testB28DamagedPhotoDeduplicationAnd10kReads() {
    FaultyGalleryFS fs;
    GalleryIndexManager gm;
    assert(gm.loadAndRecover(fs));
    std::vector<uint16_t> px, rd(GalleryFrameBytes / 2u);
    for (uint32_t s = 1u; s <= 5u; ++s) {
        makeFrame(s, px);
        assert(gm.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
    }

    // 1. Corrupt 1 photo and read it 10,000 times -> corruptPhotoCount() MUST stay == 1!
    const uint8_t bad0 = gm.physicalSlotAt(0);
    char badPath0[32];
    formatGallerySlotPath(bad0, badPath0);
    const auto savedGood0 = fs.files.at(badPath0);
    fs.files[badPath0][100] ^= 0xFFu;

    for (int i = 0; i < 10000; ++i) {
        assert(gm.loadPhysicalSlotChecked(fs, bad0, rd.data()) == FileCheckResult::ChecksumMismatch);
    }
    assert(gm.corruptPhotoCount() == 1u);
    assert(gm.uncertainPhotoCount() == 0u);
    assert(gm.totalReadFailureCount() == 10000u);
    assert(gm.transientReadFailureCount() == 0u);

    // 2. Transient I/O read failure on a DIFFERENT healthy slot MUST NOT increment corruptPhotoCount!
    const uint8_t okSlot = gm.physicalSlotAt(1);
    fs.failReadRemaining = 3;
    for (int i = 0; i < 3; ++i) {
        assert(gm.loadPhysicalSlotChecked(fs, okSlot, rd.data()) == FileCheckResult::IoError);
    }
    assert(gm.corruptPhotoCount() == 1u);
    assert(gm.uncertainPhotoCount() == 1u);
    assert(gm.transientReadFailureCount() == 3u);
    assert(gm.totalReadFailureCount() == 10003u);

    // Once transient I/O clears and slot reads cleanly, uncertainPhotoCount returns to 0!
    assert(gm.loadPhysicalSlotChecked(fs, okSlot, rd.data()) == FileCheckResult::Valid);
    assert(gm.uncertainPhotoCount() == 0u);

    // 3. Corrupt 2 MORE distinct photos -> total corruptPhotoCount == 3 (never > count)!
    const uint8_t bad1 = gm.physicalSlotAt(2);
    const uint8_t bad2 = gm.physicalSlotAt(3);
    char badPath1[32], badPath2[32];
    formatGallerySlotPath(bad1, badPath1);
    formatGallerySlotPath(bad2, badPath2);
    fs.files[badPath1][0] ^= 0x01u;
    fs.files[badPath2].resize(1024u); // InvalidSize!
    for (int i = 0; i < 10; ++i) {
        assert(!gm.loadPhysicalSlotVerified(fs, bad1, rd.data()));
        assert(!gm.loadPhysicalSlotVerified(fs, bad2, rd.data()));
    }
    assert(gm.corruptPhotoCount() == 3u);
    assert(gm.corruptPhotoCount() <= gm.count());

    // 4. Restore CRC of bad0 -> valid read clears bad0 from corruptSlotMask (count drops 3 -> 2)!
    fs.files[badPath0] = savedGood0;
    assert(gm.loadPhysicalSlotVerified(fs, bad0, rd.data()));
    assert(gm.corruptPhotoCount() == 2u);

    // 5. Delete bad1 -> clears bad1 from corruptSlotMask (count drops 2 -> 1)!
    assert(gm.deletePhotoTx(fs, 2) == CommitResult::Success);
    assert(gm.corruptPhotoCount() == 1u);

    // 6. Diagnostics JSON emits distinct corrupt, uncertain, read_fails, transient_fails!
    DeviceHealthSnapshot h{};
    h.validPhotos = gm.count();
    h.corruptPhotos = gm.corruptPhotoCount();
    h.uncertainPhotos = gm.uncertainPhotoCount();
    h.photoReadFails = gm.totalReadFailureCount();
    h.photoTransientFails = gm.transientReadFailureCount();
    char jbuf[1792]{};
    const size_t jn = formatDeviceHealthJson(h, jbuf, sizeof(jbuf));
    assert(jn > 100u && jn < sizeof(jbuf));
    const std::string js(jbuf);
    assert(js.find("\"corrupt\":1") != std::string::npos);
    assert(js.find("\"read_fails\":10023") != std::string::npos);
    assert(js.find("\"transient_fails\":3") != std::string::npos);
}

// ============================================================================
// 2. B29: Complete Closed-Loop Phone Studio Recovery Workflow (Cases A–E,
//    Token Security, Full-Album Space Freeing, Uncertainty Guard, 1k Duplicate Clicks!)
// ============================================================================
void testB29PhoneStudioClosedLoopRecovery() {
    std::vector<uint16_t> px, rd(GalleryFrameBytes / 2u);

    // 2a. Token validation strictly rejects paths, wrong slots, bad hex!
    {
        uint32_t c = 0u;
        assert(parseRecoveryToken("s0_0123abcd", 0, c) && c == 0x0123ABCDu);
        assert(parseRecoveryToken("s12_FFFFFFFF", 12, c) && c == 0xFFFFFFFFu);
        assert(!parseRecoveryToken("s1_0123abcd", 0, c));       // wrong slot
        assert(!parseRecoveryToken("../etc/passwd", 0, c));     // path traversal
        assert(!parseRecoveryToken("s13_0123abcd", 13, c));     // out-of-range slot
        assert(!parseRecoveryToken("s0_0123abc", 0, c));        // short hex
        assert(!parseRecoveryToken("s0_0123abcde", 0, c));      // long hex
        assert(!parseRecoveryToken("s0_0123abcg", 0, c));       // non-hex
        assert(!parseRecoveryToken("", 0, c));
    }

    // 2b. Case A (11 formal + 1 orphan from B25 missing newest index):
    //     Scan JSON -> Preview/Export (0 writes!) -> 10x Duplicate Restore -> Reboot -> Save works!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        for (uint32_t s = 1u; s <= 12u; ++s) {
            makeFrame(s, px);
            assert(g.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        const uint8_t orphanPhys = g.physicalSlotAt(0);
        const char *latestMeta = g.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
        fs.files.erase(latestMeta); // B25: newest index missing -> 11 formal + 1 orphan!

        GalleryIndexManager gm;
        assert(gm.loadAndRecover(fs));
        assert(gm.count() == 11u && gm.orphanPhotoFileCount() == 1u && gm.galleryState() == GalleryState::Degraded);

        // Scan inventory (0 mutations!)
        fs.mutations.reset();
        RecoveryInventory inv{};
        scanRecoveryCandidates(gm, fs, inv);
        assert(fs.mutations.total() == 0);
        assert(inv.count == 1u && inv.restorableCount == 1u && !inv.albumFull);
        assert(inv.items[0].physSlot == orphanPhys && inv.items[0].readable && inv.items[0].restorable);
        assert(!inv.items[0].hasTrustedOriginalCrc); // Bare .raw -> honest "unconfirmed original integrity"!
        assert(inv.items[0].year == 0u && inv.items[0].shotNum == 0u); // NEVER fabricated!

        char json[4096]{};
        const size_t n = formatRecoveryInventoryJson(gm, inv, json, sizeof(json));
        assert(n > 50u && n < sizeof(json));
        const std::string js(json);
        assert(js.find("\"date\":\"未知\"") != std::string::npos);
        assert(js.find("\"shot\":\"未知\"") != std::string::npos);
        assert(js.find("原始完整性未确认") != std::string::npos);

        // Preview & Export validation (Case C: strictly 0 mutations, count & totalShots unchanged!)
        uint32_t verifiedCrc = 0u;
        assert(validateRecoveryPreviewOrExport(gm, fs, orphanPhys, inv.items[0].token, verifiedCrc));
        assert(!validateRecoveryPreviewOrExport(gm, fs, orphanPhys, "s0_deadbeef", verifiedCrc));
        assert(fs.mutations.total() == 0 && gm.count() == 11u && gm.totalShots() == 11u);

        // User clicks Restore -> succeeds!
        uint32_t tokCrc = 0u;
        assert(parseRecoveryToken(inv.items[0].token, orphanPhys, tokCrc));
        assert(gm.recoverSingleOrphanPhotoTx(fs, orphanPhys, tokCrc) == CommitResult::Success);
        assert(gm.count() == 12u && gm.orphanPhotoFileCount() == 0u);
        assert(gm.galleryState() == GalleryState::Ready && gm.canSave());

        // 1,000 duplicate restore retries (phone retry / rapid double-click) -> ALL refused as AlreadyRestored!
        const uint32_t genAfter = gm.generation();
        const uint32_t shotsAfter = gm.totalShots();
        for (int dup = 0; dup < 1000; ++dup) {
            assert(gm.recoverSingleOrphanPhotoTx(fs, orphanPhys, tokCrc) == CommitResult::Failed);
            assert(gm.lastFailReason() == GalleryFailReason::AlreadyRestored);
        }
        assert(gm.count() == 12u && gm.generation() == genAfter && gm.totalShots() == shotsAfter);

        // Reboot -> restored photo STILL present & verified, and normal shooting resumes!
        FaultyGalleryFS rbFs = fs.snapshotForReboot();
        GalleryIndexManager rb;
        assert(rb.loadAndRecover(rbFs));
        assert(rb.count() == 12u && rb.galleryState() == GalleryState::Ready && rb.canSave());
        assert(rb.loadLogicalPhotoVerified(rbFs, 0, rd.data()) && frameIdFromPixels(rd) == 12u);
        makeFrame(13u, px);
        assert(rb.savePhotoTx(rbFs, px.data(), 2026, 12, 13) == CommitResult::Success);
    }

    // 2c. Case B (FULL 12/12 album + 1 verified tx_save candidate #15 — B26!):
    //     Preview/Export allowed -> Direct Restore returns AlbumFull (NO silent overwrite!) ->
    //     User explicitly frees 1 formal slot (12 -> 11, candidate untouched!) -> Restore succeeds -> Ready!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        for (uint32_t s = 1u; s <= 14u; ++s) {
            makeFrame(s, px);
            assert(g.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        // Plant complete interrupted candidate #15 with durable tx_save.bin in retired slot 1!
        const uint8_t candPhys = 1u;
        makeFrame(15u, px);
        char candPath[32];
        formatGallerySlotPath(candPhys, candPath);
        fs.files[candPath].assign(reinterpret_cast<const uint8_t *>(px.data()),
                                  reinterpret_cast<const uint8_t *>(px.data()) + GalleryFrameBytes);
        GallerySaveTxRecord tx{};
        tx.phase = static_cast<uint8_t>(PhotoTxPhase::Prepared);
        tx.physicalSlot = candPhys;
        tx.baseGeneration = g.generation();
        tx.targetGeneration = g.generation() + 1u;
        tx.shotNumber = 15u;
        tx.expectedPixelCrc = galleryCrc32Bytes(px.data(), GalleryFrameBytes);
        tx.year = 2026u; tx.month = 12u; tx.day = 30u;
        uint8_t rawTx[GallerySaveTxBytes]{};
        serializeGallerySaveTx(tx, rawTx);
        fs.files[GallerySaveTxPath].assign(rawTx, rawTx + GallerySaveTxBytes);

        GalleryIndexManager gm;
        assert(gm.loadAndRecover(fs));
        assert(gm.count() == 12u && gm.orphanPhotoFileCount() == 1u);
        assert(gm.galleryState() == GalleryState::Degraded && !gm.canSave() && gm.canFreeSlotForRecovery());

        RecoveryInventory inv{};
        scanRecoveryCandidates(gm, fs, inv);
        assert(inv.count == 1u && inv.albumFull && inv.canFreeSlot);
        assert(inv.items[0].hasTrustedOriginalCrc && inv.items[0].shotNum == 15u && inv.items[0].year == 2026u);
        assert(!inv.items[0].restorable); // Disabled until user frees 1 slot!

        char json[4096]{};
        formatRecoveryInventoryJson(gm, inv, json, sizeof(json));
        const std::string js(json);
        assert(js.find("\"album_full\":true") != std::string::npos);
        assert(js.find("\"can_free_slot\":true") != std::string::npos);
        assert(js.find("\"formal\":[") != std::string::npos);

        // Direct restore refused with AlbumFull (zero silent overwrite!)
        assert(gm.recoverSingleOrphanPhotoTx(fs, candPhys, tx.expectedPixelCrc) == CommitResult::Failed);
        assert(gm.lastFailReason() == GalleryFailReason::AlbumFull);

        // User explicitly chooses oldest formal photo (logical index 11) to free space!
        assert(gm.deletePhotoTx(fs, 11) == CommitResult::Success);
        assert(gm.count() == 11u && gm.orphanPhotoFileCount() == 1u);
        assert(gm.galleryState() == GalleryState::Degraded); // Still waiting for restore!

        // Now restore candidate #15 -> succeeds, preserves real #15 date/shotNum, cleans tx_save.bin, unlocks Ready!
        assert(gm.recoverSingleOrphanPhotoTx(fs, candPhys, tx.expectedPixelCrc) == CommitResult::Success);
        assert(gm.count() == 12u && gm.orphanPhotoFileCount() == 0u);
        assert(gm.galleryState() == GalleryState::Ready && gm.canSave());
        assert(gm.logicalPolaroidMeta(0).shotNum == 15u && gm.logicalPolaroidMeta(0).year == 2026u);
        assert(!fs.exists(GallerySaveTxPath));

        // Reboot + continue shooting #16!
        FaultyGalleryFS rbFs = fs.snapshotForReboot();
        GalleryIndexManager rb;
        assert(rb.loadAndRecover(rbFs));
        assert(rb.count() == 12u && rb.canSave() && rb.logicalPolaroidMeta(0).shotNum == 15u);
        makeFrame(16u, px);
        assert(rb.savePhotoTx(rbFs, px.data(), 2026, 12, 31) == CommitResult::Success);
    }

    // 2d. Case E (Truncated/damaged file) + Uncertainty Guard (Degraded from transient I/O) + ReadOnly/LowSpace!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        makeFrame(1u, px);
        assert(g.savePhotoTx(fs, px.data(), 2026, 12, 1) == CommitResult::Success);
        makeFrame(2u, px);
        assert(g.savePhotoTx(fs, px.data(), 2026, 12, 2) == CommitResult::Success);

        // Case E: Truncated unindexed file s5.raw -> visible as non-restorable, NEVER restorable!
        fs.files["/polaroids/s5.raw"].assign(5000u, 0xAAu);
        GalleryIndexManager gm;
        assert(gm.loadAndRecover(fs));
        RecoveryInventory inv{};
        scanRecoveryCandidates(gm, fs, inv);
        assert(inv.count == 1u && !inv.items[0].readable && !inv.items[0].restorable);
        assert(gm.recoverSingleOrphanPhotoTx(fs, 5) == CommitResult::Failed);

        // Uncertainty guard: transient read error on latest meta -> Degraded with hasUncertainty() -> REFUSES restore!
        FaultyGalleryFS uFs = fs;
        uFs.files.erase("/polaroids/s5.raw");
        const char *lm = g.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
        uFs.readFailPathSubstr = lm;
        uFs.persistentReadFail = true;
        GalleryIndexManager uGm;
        assert(uGm.loadAndRecover(uFs));
        assert(uGm.hasUncertainty() && uGm.galleryState() == GalleryState::Degraded);
        uFs.clearFaults();
        assert(uGm.recoverSingleOrphanPhotoTx(uFs, g.physicalSlotAt(0)) == CommitResult::Failed);
        assert(uGm.recoverOrphanPhotosTx(uFs) == CommitResult::Failed);
    }

    // 2e. 1,000 Candidate Recovery Stress (including Indeterminate readback + reboot reconciliation!)
    {
        FaultyGalleryFS base;
        GalleryIndexManager seed;
        assert(seed.loadAndRecover(base));
        for (uint32_t s = 1u; s <= 4u; ++s) {
            makeFrame(s, px);
            assert(seed.savePhotoTx(base, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        const uint8_t orph = seed.physicalSlotAt(0);
        const char *lm = seed.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
        base.files.erase(lm);

        for (int i = 0; i < 1000; ++i) {
            FaultyGalleryFS f = base;
            GalleryIndexManager gm;
            assert(gm.loadAndRecover(f));
            assert(gm.count() == 3u && gm.orphanPhotoFileCount() == 1u);
            if ((i % 5) == 0) {
                // Inject Indeterminate commit readback failure during restore -> reboot reconciles to 4!
                f.readFailPathSubstr = "meta_";
                f.persistentReadFail = true;
                assert(gm.recoverSingleOrphanPhotoTx(f, orph) == CommitResult::Indeterminate);
                f.clearFaults();
                FaultyGalleryFS rbFs = f.snapshotForReboot();
                GalleryIndexManager rb;
                assert(rb.loadAndRecover(rbFs));
                assert(rb.count() == 4u && rb.galleryState() == GalleryState::Ready);
            } else {
                assert(gm.recoverSingleOrphanPhotoTx(f, orph) == CommitResult::Success);
                assert(gm.count() == 4u && gm.galleryState() == GalleryState::Ready);
            }
        }
    }
}

} // namespace

int main() {
    testB28DamagedPhotoDeduplicationAnd10kReads();
    testB29PhoneStudioClosedLoopRecovery();
    std::printf("gallery_orphan_recovery_test: ALL PASS (B28 dedup+10k reads, B29 full closed-loop/full-album/token/1k dup/1k recovery)\n");
    return 0;
}
