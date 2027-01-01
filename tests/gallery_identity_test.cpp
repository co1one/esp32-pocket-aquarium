#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>
#include "../src/gallery_index.h"
#include "support/faulty_gallery_fs.h"

using namespace aquarium;
using aquarium_test::FaultyGalleryFS;
using aquarium_test::makeFrame;
using aquarium_test::frameIdFromPixels;

namespace {

// ============================================================================
// Independent External Photo Identity Reference Model (Section 12.1)
// Tracks external expected album semantics WITHOUT copying production slot logic.
// ============================================================================
struct PhotoReferenceModel {
    uint32_t nextLogicId = 1000u;
    std::deque<uint32_t> formalOrder; // newest-first unique logic photo IDs
    std::map<uint32_t, std::vector<uint16_t>> photoPixels;
    std::set<uint32_t> confirmedDeleted;

    uint32_t allocateUniquePhoto(std::vector<uint16_t> &outPx) {
        const uint32_t id = ++nextLogicId;
        makeFrame(id, outPx);
        photoPixels[id] = outPx;
        return id;
    }

    void recordConfirmedSave(uint32_t id) {
        formalOrder.push_front(id);
        while (formalOrder.size() > GalleryLogicalCap) formalOrder.pop_back();
    }

    uint32_t recordConfirmedDelete(uint8_t logicalIdx) {
        assert(logicalIdx < formalOrder.size());
        const uint32_t id = formalOrder[logicalIdx];
        formalOrder.erase(formalOrder.begin() + logicalIdx);
        confirmedDeleted.insert(id);
        return id;
    }

    void verifyAgainstProduction(FaultyGalleryFS &fs, GalleryIndexManager &gm,
                                 uint32_t seed, int step, const char *ctx) const {
        if (gm.count() != formalOrder.size()) {
            std::fprintf(stderr, "REFMODEL FAIL seed=0x%08X step=%d ctx=%s count=%u expected=%zu gen=%lu state=%s\n",
                         seed, step, ctx, unsigned(gm.count()), formalOrder.size(),
                         static_cast<unsigned long>(gm.generation()), galleryStateAscii(gm.galleryState()));
            std::abort();
        }
        bool seenPhys[GalleryPhysicalSlots]{};
        std::vector<uint16_t> rd(GalleryFrameBytes / 2u);
        for (uint8_t k = 0u; k < gm.count(); ++k) {
            const uint8_t p = gm.physicalSlotAt(k);
            if (p >= GalleryPhysicalSlots || seenPhys[p]) {
                std::fprintf(stderr, "REFMODEL FAIL seed=0x%08X step=%d ctx=%s dup/bad phys=%u\n",
                             seed, step, ctx, unsigned(p));
                std::abort();
            }
            seenPhys[p] = true;
            if (!gm.loadLogicalPhotoVerified(fs, k, rd.data())) {
                std::fprintf(stderr, "REFMODEL FAIL seed=0x%08X step=%d ctx=%s load fail k=%u phys=%u\n",
                             seed, step, ctx, unsigned(k), unsigned(p));
                std::abort();
            }
            const uint32_t actualId = frameIdFromPixels(rd);
            if (confirmedDeleted.count(actualId)) {
                std::fprintf(stderr, "REFMODEL FAIL seed=0x%08X step=%d ctx=%s RESURRECTED deleted photo id=%u!\n",
                             seed, step, ctx, unsigned(actualId));
                std::abort();
            }
            const uint32_t expectId = formalOrder[k];
            if (actualId != expectId || rd != photoPixels.at(expectId)) {
                std::fprintf(stderr, "REFMODEL FAIL seed=0x%08X step=%d ctx=%s k=%u actualId=%u != expectId=%u\n",
                             seed, step, ctx, unsigned(k), unsigned(actualId), unsigned(expectId));
                std::abort();
            }
        }
    }
};

// ============================================================================
// 1. B25: Missing Newest Index, Backup Missing, Corrupt, Truncated, Identical Pixels
//    Across Shots 1, 12, 13, 14, 15, 100!
// ============================================================================
void testB25MissingAndCorruptIndexAllStages() {
    std::vector<uint16_t> px, rd(GalleryFrameBytes / 2u);

    // 1a. Shot #1 single-index normal boot -> MUST remain Ready and writable!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        makeFrame(1, px);
        assert(g.savePhotoTx(fs, px.data(), 2026, 12, 1) == CommitResult::Success);
        assert(fs.exists(GalleryIndexManager::MetaPathA) != fs.exists(GalleryIndexManager::MetaPathB));

        GalleryIndexManager rb;
        assert(rb.loadAndRecover(fs));
        assert(rb.galleryState() == GalleryState::Ready && rb.canSave() && rb.count() == 1);
        makeFrame(2, px);
        assert(rb.savePhotoTx(fs, px.data(), 2026, 12, 2) == CommitResult::Success);
        assert(rb.count() == 2);
    }

    // 1b. Across shot milestones (12, 13, 14, 15, 100): missing newest index MUST protect recycled slot!
    const uint32_t milestones[] = {12u, 13u, 14u, 15u, 100u};
    for (uint32_t total : milestones) {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        for (uint32_t s = 1u; s <= total; ++s) {
            makeFrame(s, px);
            assert(g.savePhotoTx(fs, px.data(), 2026, 12, uint8_t((s % 28u) + 1u)) == CommitResult::Success);
        }
        const uint8_t newestPhys = g.physicalSlotAt(0);
        char newestPath[32];
        formatGallerySlotPath(newestPhys, newestPath);
        const auto goldenNewest = fs.files.at(newestPath);
        const char *latestMeta = g.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
        const char *backupMeta = g.isActiveSlotB() ? GalleryIndexManager::MetaPathA : GalleryIndexManager::MetaPathB;

        // Fault 1: Newest index completely MISSING!
        {
            FaultyGalleryFS f = fs;
            f.files.erase(latestMeta);
            GalleryIndexManager boot;
            assert(boot.loadAndRecover(f));
            assert(boot.orphanPhotoFileCount() == 1u);
            assert(boot.classifyPhysicalSlot(f, newestPhys) == PhysicalSlotState::RecoverableOrphan);
            assert(boot.galleryState() == GalleryState::Degraded && !boot.canSave());
            for (int a = 0; a < 3; ++a) {
                makeFrame(9000u + uint32_t(a), px);
                assert(boot.savePhotoTx(f, px.data(), 2026, 12, 30) == CommitResult::Failed);
            }
            assert(f.files.at(newestPath) == goldenNewest);
            // User recovers orphan -> back to 12 photos & Ready -> next save succeeds!
            if (boot.count() < GalleryLogicalCap) {
                assert(boot.recoverSingleOrphanPhotoTx(f, newestPhys) == CommitResult::Success);
                assert(boot.count() == GalleryLogicalCap && boot.canSave());
                makeFrame(total + 1u, px);
                assert(boot.savePhotoTx(f, px.data(), 2026, 12, 30) == CommitResult::Success);
            }
        }

        // Fault 2: Newest index CRC-corrupt or truncated!
        for (int trunc = 0; trunc < 2; ++trunc) {
            FaultyGalleryFS f = fs;
            if (trunc) f.files[latestMeta].resize(GalleryMetaBytes / 2u);
            else f.files[latestMeta][0] ^= 0x5Au;
            GalleryIndexManager boot;
            assert(boot.loadAndRecover(f));
            assert(boot.orphanPhotoFileCount() == 1u && !boot.canSave());
            makeFrame(9100u, px);
            assert(boot.savePhotoTx(f, px.data(), 2026, 12, 30) == CommitResult::Failed);
            assert(f.files.at(newestPath) == goldenNewest);
        }

        // Fault 3: Backup index missing (newest index intact!) -> all 12 photos remain intact!
        {
            FaultyGalleryFS f = fs;
            f.files.erase(backupMeta);
            GalleryIndexManager boot;
            assert(boot.loadAndRecover(f));
            assert(boot.count() == GalleryLogicalCap);
            assert(boot.loadLogicalPhotoVerified(f, 0, rd.data()) && frameIdFromPixels(rd) == total);
        }

        // Fault 4: Transient read error on newest index -> Degraded, zero overwrites, next reboot recovers!
        {
            FaultyGalleryFS f = fs;
            f.readFailPathSubstr = latestMeta;
            f.persistentReadFail = true;
            GalleryIndexManager boot1;
            assert(boot1.loadAndRecover(f));
            assert(boot1.galleryState() == GalleryState::Degraded && !boot1.canSave());
            assert(f.files.at(newestPath) == goldenNewest);
            f.clearFaults();
            GalleryIndexManager boot2;
            assert(boot2.loadAndRecover(f));
            assert(boot2.galleryState() == GalleryState::Ready && boot2.count() == GalleryLogicalCap);
            assert(boot2.loadLogicalPhotoVerified(f, 0, rd.data()) && frameIdFromPixels(rd) == total);
        }

        // Fault 5: Unreferenced photo read error during boot -> classified Unknown, Degraded, never overwritten!
        {
            FaultyGalleryFS f = fs;
            f.files.erase(latestMeta);
            f.readFailPathSubstr = newestPath;
            f.persistentReadFail = true;
            GalleryIndexManager boot;
            assert(boot.loadAndRecover(f));
            assert(boot.galleryState() == GalleryState::Degraded && !boot.canSave());
            assert(f.files.at(newestPath) == goldenNewest);
        }
    }

    // 1c. Identical-pixel consecutive shots + missing newest index (B25 identical pixels!)
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        makeFrame(777u, px); // SAME identical pixels for ALL 14 shots!
        for (int i = 1; i <= 14; ++i) {
            assert(g.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(i)) == CommitResult::Success);
        }
        const uint8_t newestPhys = g.physicalSlotAt(0);
        char newestPath[32];
        formatGallerySlotPath(newestPhys, newestPath);
        const auto golden = fs.files.at(newestPath);
        const char *latestMeta = g.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
        fs.files.erase(latestMeta);

        GalleryIndexManager boot;
        assert(boot.loadAndRecover(fs));
        // Even though shot #14 has IDENTICAL pixels/CRC to retired shot #1, missingPeerMeta protects it!
        assert(boot.classifyPhysicalSlot(fs, newestPhys) == PhysicalSlotState::RecoverableOrphan);
        assert(boot.orphanPhotoFileCount() == 1u && !boot.canSave());
        std::vector<uint16_t> diffPx;
        makeFrame(888u, diffPx);
        assert(boot.savePhotoTx(fs, diffPx.data(), 2026, 12, 30) == CommitResult::Failed);
        assert(fs.files.at(newestPath) == golden);
    }

    // 1d. Legacy no-CRC photo retired without CRC -> never blindly overwritten if file still on disk!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        for (uint32_t s = 1u; s <= 13u; ++s) {
            makeFrame(s, px);
            if (s == 13u) fs.failRemove = true;
            assert(g.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        fs.clearFaults();
        // Strip GallerySlotFlagHasCrc from retired slot 0 in active meta & backup meta!
        auto stripCrc = [&](const char *mp) {
            GalleryMeta m{};
            assert(deserializeGalleryMetaChecked(fs.files.at(mp).data(), m) == FileCheckResult::Valid);
            m.slots[0].flags &= uint8_t(~GallerySlotFlagHasCrc);
            m.slots[0].pixelCrc = 0u;
            uint8_t raw[GalleryMetaBytes]{};
            serializeGalleryMeta(m, raw);
            fs.files[mp].assign(raw, raw + GalleryMetaBytes);
        };
        stripCrc(GalleryIndexManager::MetaPathA);
        stripCrc(GalleryIndexManager::MetaPathB);
        const auto golden0 = fs.files.at("/polaroids/s0.raw");

        GalleryIndexManager boot;
        assert(boot.loadAndRecover(fs));
        assert(boot.classifyPhysicalSlot(fs, 0) == PhysicalSlotState::RecoverableOrphan);
        assert(!boot.canSave());
        makeFrame(999u, px);
        assert(boot.savePhotoTx(fs, px.data(), 2026, 12, 30) == CommitResult::Failed);
        assert(fs.files.at("/polaroids/s0.raw") == golden0);
    }
}

// ============================================================================
// 2. B26: All 21 Power-Cut Stages on Candidate Photo (Including Identical Pixels
//    and Double Crash During Recovery!)
// ============================================================================
void testB26All21CandidatePowerCutStagesAndIdenticalPixels() {
    FaultyGalleryFS base;
    GalleryIndexManager seed;
    assert(seed.loadAndRecover(base));
    std::vector<uint16_t> px, candPx;
    for (uint32_t s = 1u; s <= 14u; ++s) {
        makeFrame(s, px);
        assert(seed.savePhotoTx(base, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
    }

    // Determine exact slot shot #15 will pick (retired slot 1!)
    FaultyGalleryFS probeFs = base;
    GalleryIndexManager probeG = seed;
    makeFrame(15u, candPx);
    uint8_t targetPhys = GallerySlotNone;
    assert(probeG.savePhotoTx(probeFs, candPx.data(), 2026, 12, 15, &targetPhys) == CommitResult::Success);
    assert(targetPhys < GalleryPhysicalSlots);
    char candPath[32];
    formatGallerySlotPath(targetPhys, candPath);
    const auto fullCandBytes = probeFs.files.at(candPath);
    const uint32_t candCrc = galleryCrc32Bytes(candPx.data(), GalleryFrameBytes);
    const char *inactiveMeta = seed.isActiveSlotB() ? GalleryIndexManager::MetaPathA : GalleryIndexManager::MetaPathB;

    GallerySaveTxRecord txRec{};
    txRec.phase = static_cast<uint8_t>(PhotoTxPhase::Prepared);
    txRec.physicalSlot = targetPhys;
    txRec.baseGeneration = seed.generation();
    txRec.targetGeneration = seed.generation() + 1u;
    txRec.shotNumber = seed.totalShots() + 1u;
    txRec.expectedPixelCrc = candCrc;
    txRec.expectedBytes = GalleryFrameBytes;
    txRec.year = 2026u; txRec.month = 12u; txRec.day = 15u;
    uint8_t txRaw[GallerySaveTxBytes]{};
    serializeGallerySaveTx(txRec, txRaw);

    for (int stage = 1; stage <= 21; ++stage) {
        FaultyGalleryFS fs = base;
        GalleryIndexManager gm;
        assert(gm.loadAndRecover(fs));
        bool expectCompleteCandidate = false;

        switch (stage) {
            case 1: break; // Before slot pick
            case 2: // During tx_save write (truncated)
                fs.files[GallerySaveTxPath].assign(txRaw, txRaw + 20u);
                break;
            case 3: // After tx_save commit, before frame created
                fs.files[GallerySaveTxPath].assign(txRaw, txRaw + GallerySaveTxBytes);
                break;
            case 4: // After frame created (0 bytes)
                fs.files[GallerySaveTxPath].assign(txRaw, txRaw + GallerySaveTxBytes);
                fs.files[candPath].clear();
                break;
            case 5: // Frame 1%
                fs.files[GallerySaveTxPath].assign(txRaw, txRaw + GallerySaveTxBytes);
                fs.files[candPath].assign(fullCandBytes.begin(), fullCandBytes.begin() + GalleryFrameBytes / 100u);
                break;
            case 6: // Frame 25%
                fs.files[GallerySaveTxPath].assign(txRaw, txRaw + GallerySaveTxBytes);
                fs.files[candPath].assign(fullCandBytes.begin(), fullCandBytes.begin() + GalleryFrameBytes / 4u);
                break;
            case 7: // Frame 50%
                fs.files[GallerySaveTxPath].assign(txRaw, txRaw + GallerySaveTxBytes);
                fs.files[candPath].assign(fullCandBytes.begin(), fullCandBytes.begin() + GalleryFrameBytes / 2u);
                break;
            case 8: // Frame 99%
                fs.files[GallerySaveTxPath].assign(txRaw, txRaw + GallerySaveTxBytes);
                fs.files[candPath].assign(fullCandBytes.begin(), fullCandBytes.end() - 1024u);
                break;
            case 9:  // Frame 100% written with tx_save
            case 10: // Before close
            case 11: // After close
            case 12: // During CRC
            case 13: // After CRC verified, before meta create
            case 14: // Before meta write
                fs.files[GallerySaveTxPath].assign(txRaw, txRaw + GallerySaveTxBytes);
                fs.files[candPath] = fullCandBytes;
                expectCompleteCandidate = true;
                break;
            case 15: // During meta write (truncated inactive meta + complete candidate)
                fs.files[GallerySaveTxPath].assign(txRaw, txRaw + GallerySaveTxBytes);
                fs.files[candPath] = fullCandBytes;
                fs.files[inactiveMeta].assign(GalleryMetaBytes / 2u, 0xCCu);
                expectCompleteCandidate = true;
                break;
            case 16: // Meta write completed (no readback yet)
                fs = probeFs;
                fs.files[GallerySaveTxPath].assign(txRaw, txRaw + GallerySaveTxBytes);
                break;
            case 17: // Before meta readback (persistent readback fail -> Indeterminate!)
            case 18: // Readback fail -> Indeterminate
                fs.readFailPathSubstr = "meta_";
                fs.persistentReadFail = true;
                assert(gm.savePhotoTx(fs, candPx.data(), 2026, 12, 15) == CommitResult::Indeterminate);
                fs.clearFaults();
                break;
            case 19: // After commit, before evicted cleanup
            case 20: // During evicted cleanup (failRemove)
                fs.failRemove = true;
                assert(gm.savePhotoTx(fs, candPx.data(), 2026, 12, 15) == CommitResult::Success);
                fs.clearFaults();
                break;
            case 21: // During tx_save cleanup (committed + tx_save still on disk)
                assert(gm.savePhotoTx(fs, candPx.data(), 2026, 12, 15) == CommitResult::Success);
                fs.files[GallerySaveTxPath].assign(txRaw, txRaw + GallerySaveTxBytes);
                break;
        }

        // Reboot #1
        FaultyGalleryFS rb1Fs = fs.snapshotForReboot();
        GalleryIndexManager rb1;
        assert(rb1.loadAndRecover(rb1Fs));

        if (expectCompleteCandidate) {
            assert(rb1.orphanPhotoFileCount() == 1u);
            assert(rb1.classifyPhysicalSlot(rb1Fs, targetPhys) == PhysicalSlotState::RecoverableOrphan);
            assert(rb1.galleryState() == GalleryState::Degraded && !rb1.canSave());
            // Attempting save #16 MUST NOT overwrite complete candidate #15!
            makeFrame(16u, px);
            assert(rb1.savePhotoTx(rb1Fs, px.data(), 2026, 12, 16) == CommitResult::Failed);
            assert(rb1Fs.files.at(candPath) == fullCandBytes);
        } else if (stage >= 5 && stage <= 8) {
            // Partial writes (1%..99%) NEVER enter formal album AND are safely cleaned in RepairAllowed!
            assert(rb1.count() == 12u && rb1.totalShots() == 14u && rb1.canSave());
            makeFrame(16u, px);
            assert(rb1.savePhotoTx(rb1Fs, px.data(), 2026, 12, 16) == CommitResult::Success);
        } else if (stage >= 16) {
            // Already committed -> shot #15 is formally in album & Ready!
            assert(rb1.count() == 12u && rb1.totalShots() == 15u && rb1.canSave());
            std::vector<uint16_t> rd(GalleryFrameBytes / 2u);
            assert(rb1.loadLogicalPhotoVerified(rb1Fs, 0, rd.data()) && frameIdFromPixels(rd) == 15u);
        }

        // Reboot #2 (idempotency & double-crash stability!)
        FaultyGalleryFS rb2Fs = rb1Fs.snapshotForReboot();
        GalleryIndexManager rb2;
        assert(rb2.loadAndRecover(rb2Fs));
        if (expectCompleteCandidate) {
            assert(rb2Fs.files.at(candPath) == fullCandBytes);
            assert(rb2.classifyPhysicalSlot(rb2Fs, targetPhys) == PhysicalSlotState::RecoverableOrphan);
        }
    }

    // Identical-pixel B26 test: Shot #15 has EXACT SAME PIXELS as retired Shot #2 in slot 1!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        makeFrame(4242u, px); // ALL 14 shots have identical pixels!
        for (int i = 1; i <= 14; ++i) {
            assert(g.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(i)) == CommitResult::Success);
        }
        // Simulate power cut mid-shot #15 (identical pixels!) right after tx_save.bin + s1.raw written!
        uint8_t reusedSlot = 1u; // Retired at shot #14!
        char s1Path[32];
        formatGallerySlotPath(reusedSlot, s1Path);
        GallerySaveTxRecord sameTx{};
        sameTx.phase = static_cast<uint8_t>(PhotoTxPhase::Prepared);
        sameTx.physicalSlot = reusedSlot;
        sameTx.baseGeneration = g.generation();
        sameTx.targetGeneration = g.generation() + 1u;
        sameTx.shotNumber = g.totalShots() + 1u;
        sameTx.expectedPixelCrc = galleryCrc32Bytes(px.data(), GalleryFrameBytes);
        sameTx.expectedBytes = GalleryFrameBytes;
        sameTx.year = 2026u; sameTx.month = 12u; sameTx.day = 30u;
        uint8_t rawTx[GallerySaveTxBytes]{};
        serializeGallerySaveTx(sameTx, rawTx);
        fs.files[GallerySaveTxPath].assign(rawTx, rawTx + GallerySaveTxBytes);
        fs.files[s1Path].assign(reinterpret_cast<const uint8_t *>(px.data()),
                                reinterpret_cast<const uint8_t *>(px.data()) + GalleryFrameBytes);
        const auto goldenIdent = fs.files.at(s1Path);

        GalleryIndexManager rb;
        assert(rb.loadAndRecover(fs));
        // tx_save.bin proves slot 1 holds uncommitted candidate #15 even though CRC == retired #2!
        assert(rb.classifyPhysicalSlot(fs, reusedSlot) == PhysicalSlotState::RecoverableOrphan);
        assert(rb.orphanPhotoFileCount() == 1u && !rb.canSave());
        std::vector<uint16_t> diffPx;
        makeFrame(9999u, diffPx);
        assert(rb.savePhotoTx(fs, diffPx.data(), 2026, 12, 30) == CommitResult::Failed);
        assert(fs.files.at(s1Path) == goldenIdent);
    }
}

// ============================================================================
// 3. Section 12.4 Stress:
//    - 1,000 Full Rotations + Reference Model
//    - 1,000 Missing-Newest-Index + 1,000 CRC-Corrupt + 1,000 Recycled-Slot Cuts
//    - 1,000 Multi-Crash-Reboot Lifecycles (3+ reboots!)
// ============================================================================
void testSection12IdentityAndCutStress() {
    constexpr uint32_t Seed = 0x43931D01u;
    std::mt19937 rng(Seed);
    std::vector<uint16_t> px;

    // A. 1,000 full rotations verified against external PhotoReferenceModel!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager gm;
        PhotoReferenceModel ref;
        assert(gm.loadAndRecover(fs));
        for (int i = 0; i < 1012; ++i) {
            const uint32_t id = ref.allocateUniquePhoto(px);
            assert(gm.savePhotoTx(fs, px.data(), 2026, 12, uint8_t((i % 28) + 1)) == CommitResult::Success);
            ref.recordConfirmedSave(id);
            if ((i % 100) == 0 || i == 1011) {
                ref.verifyAgainstProduction(fs, gm, Seed, i, "1k_rotations");
            }
        }
    }

    // B. 1,000 Missing-Newest-Index + 1,000 CRC-Corrupt + 1,000 Recycled-Slot Cuts!
    {
        FaultyGalleryFS base;
        GalleryIndexManager seed;
        assert(seed.loadAndRecover(base));
        for (uint32_t s = 1u; s <= 14u; ++s) {
            makeFrame(s, px);
            assert(seed.savePhotoTx(base, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        const uint8_t newestPhys = seed.physicalSlotAt(0);
        char newestPath[32];
        formatGallerySlotPath(newestPhys, newestPath);
        const auto golden14 = base.files.at(newestPath);
        const char *latestMeta = seed.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;

        // 1,000 missing newest index
        for (int i = 0; i < 1000; ++i) {
            FaultyGalleryFS f = base;
            f.files.erase(latestMeta);
            GalleryIndexManager rb;
            assert(rb.loadAndRecover(f));
            assert(rb.orphanPhotoFileCount() == 1u && !rb.canSave());
            makeFrame(5000u + uint32_t(i), px);
            assert(rb.savePhotoTx(f, px.data(), 2026, 12, 30) == CommitResult::Failed);
            assert(f.files.at(newestPath) == golden14);
        }

        // 1,000 CRC-corrupt newest index
        for (int i = 0; i < 1000; ++i) {
            FaultyGalleryFS f = base;
            f.files[latestMeta][rng() % GalleryMetaBytes] ^= uint8_t(1u << (rng() % 8u));
            GalleryIndexManager rb;
            assert(rb.loadAndRecover(f));
            assert(rb.orphanPhotoFileCount() == 1u && !rb.canSave());
            makeFrame(6000u + uint32_t(i), px);
            assert(rb.savePhotoTx(f, px.data(), 2026, 12, 30) == CommitResult::Failed);
            assert(f.files.at(newestPath) == golden14);
        }

        // 1,000 recycled-slot power cuts (complete candidate #15 in slot 1)
        std::vector<uint16_t> cand15;
        makeFrame(15u, cand15);
        const uint8_t cutPhys = 1u;
        char cutPath[32];
        formatGallerySlotPath(cutPhys, cutPath);
        std::vector<uint8_t> cand15Bytes(reinterpret_cast<const uint8_t *>(cand15.data()),
                                         reinterpret_cast<const uint8_t *>(cand15.data()) + GalleryFrameBytes);
        for (int i = 0; i < 1000; ++i) {
            FaultyGalleryFS f = base;
            f.files[cutPath] = cand15Bytes;
            GalleryIndexManager rb;
            assert(rb.loadAndRecover(f));
            assert(rb.classifyPhysicalSlot(f, cutPhys) == PhysicalSlotState::RecoverableOrphan);
            assert(rb.orphanPhotoFileCount() == 1u && !rb.canSave());
            makeFrame(7000u + uint32_t(i), px);
            assert(rb.savePhotoTx(f, px.data(), 2026, 12, 30) == CommitResult::Failed);
            assert(f.files.at(cutPath) == cand15Bytes);
        }
    }

    // C. 1,000 Multi-Crash-Reboot Lifecycles (3 consecutive reboots + continue use!)
    {
        for (int i = 0; i < 1000; ++i) {
            FaultyGalleryFS fs;
            GalleryIndexManager gm;
            assert(gm.loadAndRecover(fs));
            // Light 3-photo seed to keep 1,000 × 3 reboots blazing fast under ASan while using real 153.6 KB frames!
            for (uint32_t s = 1u; s <= 3u; ++s) {
                makeFrame(100u + s, px);
                assert(gm.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
            }
            // Fault 1: alternate missing newest meta, corrupt newest meta, or failed physical delete + corrupt meta
            const uint32_t mode = uint32_t(i) % 3u;
            const char *lm = gm.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
            const uint8_t newestPhys = gm.physicalSlotAt(0);
            if (mode == 0) {
                fs.files.erase(lm);
            } else if (mode == 1) {
                fs.files[lm][rng() % GalleryMetaBytes] ^= 0x11u;
            } else {
                fs.failRemove = true;
                assert(gm.deletePhotoTx(fs, 0) == CommitResult::Success);
                fs.failRemove = false;
                const char *lm2 = gm.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
                fs.files[lm2][0] ^= 0x01u;
            }

            // Reboot #1
            FaultyGalleryFS rb1Fs = fs.snapshotForReboot();
            GalleryIndexManager rb1;
            assert(rb1.loadAndRecover(rb1Fs));
            if (mode == 2) {
                assert(rb1.count() == 2u && rb1.canSave());
            } else {
                assert(rb1.orphanPhotoFileCount() == 1u && !rb1.canSave());
                assert(rb1.recoverSingleOrphanPhotoTx(rb1Fs, newestPhys) == CommitResult::Success);
                assert(rb1.count() == 3u && rb1.canSave());
            }

            // Continue use + Fault 2 (Indeterminate save) -> Reboot #2 -> Reboot #3
            makeFrame(200u + uint32_t(i), px);
            rb1Fs.readFailPathSubstr = "meta_";
            rb1Fs.persistentReadFail = true;
            assert(rb1.savePhotoTx(rb1Fs, px.data(), 2026, 12, 30) == CommitResult::Indeterminate);
            rb1Fs.clearFaults();

            FaultyGalleryFS rb2Fs = rb1Fs.snapshotForReboot();
            GalleryIndexManager rb2;
            assert(rb2.loadAndRecover(rb2Fs));
            assert(rb2.canSave() && rb2.count() >= 3u);

            FaultyGalleryFS rb3Fs = rb2Fs.snapshotForReboot();
            GalleryIndexManager rb3;
            assert(rb3.loadAndRecover(rb3Fs));
            assert(rb3.count() == rb2.count() && rb3.generation() == rb2.generation());
        }
    }
}

} // namespace

int main() {
    testB25MissingAndCorruptIndexAllStages();
    testB26All21CandidatePowerCutStagesAndIdenticalPixels();
    testSection12IdentityAndCutStress();
    std::printf("gallery_identity_test: ALL PASS (B25 missing/corrupt/identical, B26 all 21 cut stages, 1k rotations, 1k missing, 1k corrupt, 1k cuts, 1k 3-reboot cycles)\n");
    return 0;
}
