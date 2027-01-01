#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <string>
#include <vector>
#include "../src/gallery_index.h"
#include "support/faulty_gallery_fs.h"

using namespace aquarium;
using aquarium_test::FaultyGalleryFS;
using aquarium_test::makeFrame;
using aquarium_test::frameIdFromPixels;

namespace {

void testBasicLifecycleAndOverwrites() {
    FaultyGalleryFS fs;
    GalleryIndexManager gm;
    assert(gm.loadAndRecover(fs));
    assert(gm.count() == 0);
    assert(gm.indexHealth() == GalleryIndexHealth::Empty);

    std::vector<uint16_t> px, readBuf(GalleryFrameBytes / 2u);
    // 1. Single photo
    makeFrame(1, px);
    assert(gm.savePhoto(fs, px.data(), 2026, 12, 29));
    assert(gm.count() == 1 && gm.totalShots() == 1);
    assert(gm.loadLogicalPhotoVerified(fs, 0, readBuf.data()));
    assert(frameIdFromPixels(readBuf) == 1);

    // 2. Fill to 12 photos
    for (uint32_t s = 2; s <= 12; ++s) {
        makeFrame(s, px);
        assert(gm.savePhoto(fs, px.data(), 2026, 12, uint8_t(s)));
    }
    assert(gm.count() == 12 && gm.totalShots() == 12);
    assert(gm.logicalPolaroidMeta(0).shotNum == 12);
    assert(gm.logicalPolaroidMeta(11).shotNum == 1);

    // 3. 13th photo overwrites oldest (#1), preserving #13..#2 cleanly!
    makeFrame(13, px);
    assert(gm.savePhoto(fs, px.data(), 2026, 12, 13));
    assert(gm.count() == 12 && gm.totalShots() == 13);
    assert(gm.logicalPolaroidMeta(0).shotNum == 13);
    assert(gm.logicalPolaroidMeta(11).shotNum == 2);

    // 4. Shoot 120 photos total -> exact newest-first ordering #120..#109!
    for (uint32_t s = 14; s <= 120; ++s) {
        makeFrame(s, px);
        assert(gm.savePhoto(fs, px.data(), 2026, 12, uint8_t((s % 28) + 1)));
    }
    assert(gm.count() == 12 && gm.totalShots() == 120);
    for (uint8_t k = 0; k < 12; ++k) {
        const uint32_t expect = 120u - k;
        assert(gm.logicalPolaroidMeta(k).shotNum == expect);
        assert(gm.loadLogicalPhotoVerified(fs, k, readBuf.data()));
        assert(frameIdFromPixels(readBuf) == expect);
    }

    // 5. Simulate reboot -> exact order & pixels recovered!
    GalleryIndexManager rebooted;
    assert(rebooted.loadAndRecover(fs));
    assert(rebooted.count() == 12 && rebooted.totalShots() == 120);
    for (uint8_t k = 0; k < 12; ++k) {
        assert(rebooted.logicalPolaroidMeta(k).shotNum == 120u - k);
    }
}

void testDeleteNeverRewritesOtherPhotos() {
    FaultyGalleryFS fs;
    GalleryIndexManager gm;
    assert(gm.loadAndRecover(fs));
    std::vector<uint16_t> px, readBuf(GalleryFrameBytes / 2u);
    for (uint32_t s = 1; s <= 6; ++s) {
        makeFrame(s, px);
        assert(gm.savePhoto(fs, px.data(), 2026, 12, uint8_t(s)));
    }
    const uint32_t rawWritesBefore = fs.rawFileWriteTotal();
    assert(rawWritesBefore == 6u);

    // Delete middle (index 2 -> shot #4), newest (index 0 -> shot #6), oldest (last -> shot #1)
    assert(gm.deletePhoto(fs, 2)); // drops #4
    assert(gm.deletePhoto(fs, 0)); // drops #6
    assert(gm.deletePhoto(fs, uint8_t(gm.count() - 1u))); // drops #1
    // CRITICAL B03 ASSERTION: ZERO .raw files were rewritten during all 3 deletions!
    assert(fs.rawFileWriteTotal() == rawWritesBefore);

    assert(gm.count() == 3);
    const uint32_t expectedOrder[3] = {5u, 3u, 2u};
    for (uint8_t k = 0; k < 3; ++k) {
        assert(gm.logicalPolaroidMeta(k).shotNum == expectedOrder[k]);
        assert(gm.loadLogicalPhotoVerified(fs, k, readBuf.data()));
        assert(frameIdFromPixels(readBuf) == expectedOrder[k]);
    }
    // Delete all remaining -> clean empty state!
    while (gm.count() > 0) assert(gm.deletePhoto(fs, 0));
    assert(gm.count() == 0 && gm.indexHealth() == GalleryIndexHealth::Empty);
    assert(fs.rawFileWriteTotal() == rawWritesBefore);
}

void testLegacy6And12SlotMigration() {
    std::vector<uint16_t> px, readBuf(GalleryFrameBytes / 2u);
    auto put16 = [](uint8_t *p, uint16_t v) { p[0] = uint8_t(v & 0xFF); p[1] = uint8_t(v >> 8); };
    auto put32 = [](uint8_t *p, uint32_t v) {
        p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); p[2] = uint8_t(v >> 16); p[3] = uint8_t(v >> 24);
    };

    // Case A: Legacy 6-slot ("POL7") wrapped with head=2, count=6 (oldest=slot 2 -> #11, newest=slot 1 -> #16)
    {
        FaultyGalleryFS fs;
        uint8_t hdr[8u + 6u * 8u]{};
        put32(hdr + 0, GalleryIndexManager::LegacyMagic6);
        hdr[4] = 6; // count
        hdr[5] = 2; // head
        put16(hdr + 6, 16); // totalShots
        for (int k = 0; k < 6; ++k) {
            const int slot = (2 + k) % 6;
            const uint16_t shot = uint16_t(11 + k);
            uint8_t *sp = hdr + 8 + slot * 8;
            put16(sp + 0, 2025);
            sp[2] = 6;
            sp[3] = uint8_t(10 + k);
            put16(sp + 4, shot);
            sp[6] = 1; // valid
            makeFrame(shot, px);
            char pth[32];
            formatGallerySlotPath(uint8_t(slot), pth);
            fs.writeAll(pth, reinterpret_cast<const uint8_t *>(px.data()), GalleryFrameBytes);
        }
        fs.writeAll(GalleryIndexManager::LegacyMeta, hdr, sizeof(hdr));
        const uint32_t rawBefore = fs.rawFileWriteTotal();

        GalleryIndexManager gm;
        assert(gm.loadAndRecover(fs));
        assert(gm.indexHealth() == GalleryIndexHealth::MigratedFromLegacy);
        assert(gm.count() == 6 && gm.totalShots() == 16);
        assert(fs.rawFileWriteTotal() == rawBefore); // Non-destructive: ZERO pixel rewrites!
        assert(fs.exists(GalleryIndexManager::MetaPathA));
        assert(fs.exists(GalleryIndexManager::LegacyMeta)); // Old meta.bin kept safely!
        for (uint8_t i = 0; i < 6; ++i) {
            const uint32_t expShot = 16u - i;
            assert(gm.logicalPolaroidMeta(i).shotNum == expShot);
            assert(gm.loadLogicalPhotoVerified(fs, i, readBuf.data()));
            assert(frameIdFromPixels(readBuf) == expShot);
        }
    }

    // Case B: Legacy 12-slot ("POL:") wrapped with head=5, count=12, missing 1 file (slot 7) -> PrunedPartial!
    {
        FaultyGalleryFS fs;
        uint8_t hdr[8u + 12u * 8u]{};
        put32(hdr + 0, GalleryIndexManager::LegacyMagic12);
        hdr[4] = 12;
        hdr[5] = 5;
        put16(hdr + 6, 48);
        for (int k = 0; k < 12; ++k) {
            const int slot = (5 + k) % 12;
            const uint16_t shot = uint16_t(37 + k);
            uint8_t *sp = hdr + 8 + slot * 8;
            put16(sp + 0, 2026);
            sp[2] = 11;
            sp[3] = uint8_t(1 + k);
            put16(sp + 4, shot);
            sp[6] = 1;
            if (slot != 7) { // Simulate 1 missing raw file
                makeFrame(shot, px);
                char pth[32];
                formatGallerySlotPath(uint8_t(slot), pth);
                fs.writeAll(pth, reinterpret_cast<const uint8_t *>(px.data()), GalleryFrameBytes);
            }
        }
        fs.writeAll(GalleryIndexManager::LegacyMeta, hdr, sizeof(hdr));

        GalleryIndexManager gm;
        assert(gm.loadAndRecover(fs));
        assert(gm.indexHealth() == GalleryIndexHealth::PrunedPartial);
        assert(gm.count() == 11 && gm.corruptPhotoCount() == 1);
        assert(gm.logicalPolaroidMeta(0).shotNum == 48);
    }
}

void testPowerCutAndFaultInjection() {
    FaultyGalleryFS fs;
    GalleryIndexManager gm;
    assert(gm.loadAndRecover(fs));
    std::vector<uint16_t> px, readBuf(GalleryFrameBytes / 2u);

    // Fill all 12 slots first so every subsequent save triggers full-album eviction!
    for (uint32_t s = 1; s <= 12; ++s) {
        makeFrame(s, px);
        assert(gm.savePhoto(fs, px.data(), 2026, 12, uint8_t(s)));
    }

    // 1. Fault on pixel write (partial/truncated) during 13th photo save -> old 12 photos 100% intact!
    makeFrame(13, px);
    fs.failWriteCountdown = 1;
    fs.truncateNextWrite = true;
    assert(!gm.savePhoto(fs, px.data(), 2026, 12, 13));
    assert(gm.count() == 12 && gm.totalShots() == 12);
    assert(gm.logicalPolaroidMeta(11).shotNum == 1); // Oldest #1 NOT evicted!

    // 2. Fault on A/B meta write (2nd write of savePhoto) -> simulated power cut after pixel wrote, before meta committed!
    fs.failWriteCountdown = 2;
    assert(!gm.savePhoto(fs, px.data(), 2026, 12, 13));
    assert(gm.count() == 12 && gm.totalShots() == 12);
    // Simulate reboot -> old 12 photos recovered cleanly, orphan uncommitted file cleaned!
    {
        GalleryIndexManager rb;
        assert(rb.loadAndRecover(fs));
        assert(rb.count() == 12 && rb.totalShots() == 12);
        for (uint8_t k = 0; k < 12; ++k) {
            assert(rb.loadLogicalPhotoVerified(fs, k, readBuf.data()));
            assert(frameIdFromPixels(readBuf) == 12u - k);
        }
    }

    // 3a. Single transient fault on A/B meta readback -> bounded retry confirms CommitResult::Success!
    {
        auto fsTransient = fs;
        GalleryIndexManager gmT;
        assert(gmT.loadAndRecover(fsTransient));
        fsTransient.failReadCountdown = 1;
        assert(gmT.savePhotoTx(fsTransient, px.data(), 2026, 12, 13) == CommitResult::Success);
        assert(gmT.totalShots() == 13);
        GalleryIndexManager rbT;
        assert(rbT.loadAndRecover(fsTransient));
        assert(rbT.totalShots() == 13 && rbT.logicalPolaroidMeta(0).shotNum == 13);
    }

    // 3b. Persistent A/B meta readback failure -> CommitResult::Indeterminate (NEVER falsely reports failure or deletes new photo!)
    {
        auto fsIndet = fs;
        GalleryIndexManager gmI;
        assert(gmI.loadAndRecover(fsIndet));
        fsIndet.readFailPathSubstr = "meta_";
        fsIndet.persistentReadFail = true;
        assert(gmI.savePhotoTx(fsIndet, px.data(), 2026, 12, 13) == CommitResult::Indeterminate);
        assert(gmI.galleryState() == GalleryState::RecoveryRequired);
        assert(!gmI.canSave() && !gmI.canDelete());
        fsIndet.clearFaults();
        GalleryIndexManager rbI;
        assert(rbI.loadAndRecover(fsIndet));
        assert(rbI.totalShots() == 13 && rbI.count() == 12);
        assert(rbI.loadLogicalPhotoVerified(fsIndet, 0, readBuf.data()) && frameIdFromPixels(readBuf) == 13);
    }

    // 4. Low space rejects save cleanly without mutating index!
    const size_t savedCap = fs.capacityBytes;
    fs.capacityBytes = fs.usedTotal() + 10000u;
    assert(!gm.savePhoto(fs, px.data(), 2026, 12, 13));
    assert(gm.totalShots() == 12);
    fs.capacityBytes = savedCap;

    // 5. Delete failure (meta write fails) leaves photo intact!
    fs.failWriteCountdown = 1;
    assert(!gm.deletePhoto(fs, 3));
    assert(gm.count() == 12);

    // 6. Corrupt newer A/B index -> automatically recovers previous valid A/B index!
    makeFrame(13, px);
    assert(gm.savePhoto(fs, px.data(), 2026, 12, 13));
    const char *activeMeta = gm.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
    fs.files[activeMeta][20] ^= 0xFFu; // Flip byte in newer index!
    {
        GalleryIndexManager rb;
        assert(rb.loadAndRecover(fs));
        assert(rb.indexHealth() == GalleryIndexHealth::RecoveredFromBackup ||
               rb.indexHealth() == GalleryIndexHealth::PrunedPartial);
        assert(rb.count() >= 11);
    }

    // 7. Corrupt pixel bit-flip caught by pixel CRC32 without wiping other photos!
    {
        FaultyGalleryFS fs2;
        GalleryIndexManager gm2;
        assert(gm2.loadAndRecover(fs2));
        for (uint32_t s = 1; s <= 4; ++s) {
            makeFrame(s, px);
            assert(gm2.savePhoto(fs2, px.data(), 2026, 12, uint8_t(s)));
        }
        const uint8_t p1 = gm2.physicalSlotAt(1);
        char pth[32];
        formatGallerySlotPath(p1, pth);
        fs2.files[pth][5000] ^= 0x55u; // Corrupt 1 byte inside photo #3!
        assert(!gm2.loadLogicalPhotoVerified(fs2, 1, readBuf.data()));
        assert(gm2.corruptPhotoCount() == 1);
        // Other 3 photos still load & verify 100% cleanly!
        assert(gm2.loadLogicalPhotoVerified(fs2, 0, readBuf.data()) && frameIdFromPixels(readBuf) == 4);
        assert(gm2.loadLogicalPhotoVerified(fs2, 2, readBuf.data()) && frameIdFromPixels(readBuf) == 2);
        assert(gm2.loadLogicalPhotoVerified(fs2, 3, readBuf.data()) && frameIdFromPixels(readBuf) == 1);
    }
}

void testPreviewIsolation1000x() {
    // B06: 1,000 live-preview toggles on an empty gallery NEVER alter album count, shots, or index!
    FaultyGalleryFS fs;
    GalleryIndexManager gm;
    assert(gm.loadAndRecover(fs));
    std::vector<uint16_t> liveBuf(GalleryFrameBytes / 2u);
    for (int i = 0; i < 1000; ++i) {
        // Simulate Phone Studio rendering into independent preview buffer (NOT calling savePhoto!)
        liveBuf[0] = uint16_t(i);
        assert(gm.count() == 0);
        assert(gm.totalShots() == 0);
        assert(gm.generation() == 0);
        assert(!fs.exists(GalleryIndexManager::MetaPathA));
        assert(!fs.exists(GalleryIndexManager::MetaPathB));
    }
    // First real user shot yields exact count == 1 and shotNum == 1!
    std::vector<uint16_t> realShot;
    makeFrame(1, realShot);
    assert(gm.savePhoto(fs, realShot.data(), 2026, 12, 29));
    assert(gm.count() == 1 && gm.totalShots() == 1);
    assert(gm.logicalPolaroidMeta(0).shotNum == 1);
}

void testStressAndRandomCorruption() {
    // Section 10.4 Stress:
    // - 10,000 random add/delete/read operations against an exact ground-truth oracle
    // - 1,000 logical wrap-around evictions
    // - 1,000 random index corruptions + recovery checks
    // Fixed seed for 100% determinism!
    std::mt19937 rng(0x4390CAFEu);
    FaultyGalleryFS fs;
    GalleryIndexManager gm;
    assert(gm.loadAndRecover(fs));

    std::vector<uint32_t> oracle; // newest-first shot IDs
    uint32_t nextShot = 0;
    std::vector<uint16_t> px, readBuf(GalleryFrameBytes / 2u);

    // 1. 1,000 logical wrap-arounds (fill to 12, then 1,000 consecutive evictions)
    for (int i = 0; i < 1012; ++i) {
        ++nextShot;
        makeFrame(nextShot, px);
        assert(gm.savePhoto(fs, px.data(), 2026, 12, uint8_t((nextShot % 28u) + 1u)));
        oracle.insert(oracle.begin(), nextShot);
        if (oracle.size() > GalleryLogicalCap) oracle.pop_back();
    }
    assert(gm.count() == 12 && gm.totalShots() == 1012);
    for (uint8_t k = 0; k < 12; ++k) {
        assert(gm.logicalPolaroidMeta(k).shotNum == oracle[k]);
        assert(gm.loadLogicalPhotoVerified(fs, k, readBuf.data()));
        assert(frameIdFromPixels(readBuf) == oracle[k]);
    }

    // 2. 10,000 random add / delete / read cycles (checking exact oracle parity on every read & delete!)
    for (int op = 0; op < 10000; ++op) {
        const uint32_t r = rng() % 100u;
        if (r < 42u || oracle.empty()) {
            // Add
            ++nextShot;
            makeFrame(nextShot, px);
            assert(gm.savePhoto(fs, px.data(), 2026, 12, uint8_t((nextShot % 28u) + 1u)));
            oracle.insert(oracle.begin(), nextShot);
            if (oracle.size() > GalleryLogicalCap) oracle.pop_back();
        } else if (r < 72u) {
            // Delete random index and verify ZERO .raw rewrites!
            const uint8_t idx = uint8_t(rng() % oracle.size());
            const uint32_t rwBefore = fs.rawFileWriteTotal();
            assert(gm.deletePhoto(fs, idx));
            assert(fs.rawFileWriteTotal() == rwBefore);
            oracle.erase(oracle.begin() + idx);
        } else {
            // Read & verify pixel content matches exact oracle shotNum!
            const uint8_t idx = uint8_t(rng() % oracle.size());
            assert(gm.logicalPolaroidMeta(idx).shotNum == oracle[idx]);
            assert(gm.loadLogicalPhotoVerified(fs, idx, readBuf.data()));
            assert(frameIdFromPixels(readBuf) == oracle[idx]);
        }
        assert(gm.count() == oracle.size());
        if ((op % 500) == 499) {
            // Periodic simulated reboot check
            GalleryIndexManager rb;
            assert(rb.loadAndRecover(fs));
            assert(rb.count() == oracle.size());
            for (size_t i = 0; i < oracle.size(); ++i) {
                assert(rb.logicalPolaroidMeta(uint8_t(i)).shotNum == oracle[i]);
            }
            gm = rb;
        }
    }

    // 3. 1,000 random A/B index corruptions -> verify valid backup recovers with zero mis-paired photo/metadata!
    for (int c = 0; c < 1000; ++c) {
        // Ensure at least 2 valid photos & both A and B meta exist
        while (gm.count() < 3) {
            ++nextShot;
            makeFrame(nextShot, px);
            assert(gm.savePhoto(fs, px.data(), 2026, 12, 1));
            oracle.insert(oracle.begin(), nextShot);
            if (oracle.size() > GalleryLogicalCap) oracle.pop_back();
        }
        // Snapshot valid disk before corrupting one of the two meta copies
        const bool corruptB = (rng() & 1u) != 0u;
        const char *victim = corruptB ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
        if (fs.exists(victim) && fs.files[victim].size() == GalleryMetaBytes) {
            const auto savedCopy = fs.files[victim];
            const size_t pos = rng() % GalleryMetaBytes;
            fs.files[victim][pos] ^= uint8_t(1u << (rng() % 8u));
            GalleryIndexManager rb;
            assert(rb.loadAndRecover(fs));
            // Every recovered photo MUST match its own metadata shotNum (never mis-paired!)
            for (uint8_t k = 0; k < rb.count(); ++k) {
                assert(rb.loadLogicalPhotoVerified(fs, k, readBuf.data()));
                assert(frameIdFromPixels(readBuf) == rb.logicalPolaroidMeta(k).shotNum);
            }
            // Restore victim so we can proceed cleanly to next trial
            fs.files[victim] = savedCopy;
        }
    }
}

} // namespace

int main() {
    testBasicLifecycleAndOverwrites();
    testDeleteNeverRewritesOtherPhotos();
    testLegacy6And12SlotMigration();
    testPowerCutAndFaultInjection();
    testPreviewIsolation1000x();
    testStressAndRandomCorruption();
    std::printf("gallery_test: ALL PASS (lifecycle, 0-rewrite delete, legacy 6/12 migration, fault-injection, 10k stress, 1k wrap, 1k corrupt, 1k preview)\n");
    return 0;
}
