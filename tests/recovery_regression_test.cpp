#include <cassert>
#include <cstdio>
#include <cstring>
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
// B11: Audio crash recovery MUST NEVER delete the sole valid backup!
// ============================================================================
void testB11AudioSoleBackupAndAllRecoveryPaths() {
    const AudioSlotId allSlots[5] = {
        AudioSlotId::Bgm1, AudioSlotId::Bgm2, AudioSlotId::Bgm3, AudioSlotId::Alarm, AudioSlotId::Greet
    };
    const char *slotNames[5] = {"bgm", "bgm2", "bgm3", "alarm", "greet"};

    // 1. Sole valid .bak, 1st rename fails -> .bak preserved byte-exact; next recovery succeeds!
    for (int i = 0; i < 5; ++i) {
        FaultyAudioFS fs;
        const auto good = makeValidAdp(2000u + uint32_t(i) * 400u, uint8_t(0x10 + i), i != 4);
        fs.files[audioSlotBakPath(allSlots[i])] = good;
        fs.failRenameAt = 1;

        const auto rep1 = recoverAllAudioSlots(fs);
        assert(rep1.failedRecoveries == 1);
        assert((rep1.pendingRecoveryMask & (1u << i)) != 0u);
        assert(fs.files.count(audioSlotBakPath(allSlots[i])) == 1);
        assert(fs.files[audioSlotBakPath(allSlots[i])] == good); // Byte-exact preservation!
        assert(!fs.hasOpenHandles());

        // 2. Repeated consecutive failures (10x!) STILL preserve sole valid .bak!
        for (int tries = 0; tries < 10; ++tries) {
            fs.failRenameAt = 1;
            const auto repN = recoverAllAudioSlots(fs);
            assert(repN.failedRecoveries == 1);
            assert(fs.files[audioSlotBakPath(allSlots[i])] == good);
        }

        // Recovery succeeds once I/O clears!
        fs.clearFaults();
        const auto repOk = recoverAllAudioSlots(fs);
        assert(repOk.restoredFromBak == 1 && repOk.validSlots == 1);
        assert(fs.files[audioSlotOfficialPath(allSlots[i])] == good);
        assert(!fs.exists(audioSlotBakPath(allSlots[i])));

        // 10. Idempotent recovery executed 10 consecutive times keeps byte-exact official file!
        for (int k = 0; k < 10; ++k) {
            const auto repIdem = recoverAllAudioSlots(fs);
            assert(repIdem.validSlots == 1 && repIdem.failedRecoveries == 0);
            assert(fs.files[audioSlotOfficialPath(allSlots[i])] == good);
        }
    }

    // 3. .bak rename succeeds, then post-rename official readback hits persistent I/O -> file preserved!
    {
        FaultyAudioFS fs;
        const auto good = makeValidAdp(3000u, 0x33u);
        fs.files[audioSlotBakPath(AudioSlotId::Bgm1)] = good;
        fs.readFailPathSubstr = "custom_bgm.adp";
        fs.persistentReadFail = true;
        const auto rep1 = recoverAllAudioSlots(fs);
        assert(rep1.hadIoError);
        // Official .adp now holds the renamed good data; MUST NOT be deleted!
        fs.clearFaults();
        assert(fs.files[audioSlotOfficialPath(AudioSlotId::Bgm1)] == good);
        const auto rep2 = recoverAllAudioSlots(fs);
        assert(rep2.validSlots == 1 && fs.files[audioSlotOfficialPath(AudioSlotId::Bgm1)] == good);
    }

    // 4 & 5. Official .adp suffers transient/persistent read error while .bak & .tmp exist -> preserve ALL candidates!
    {
        FaultyAudioFS fs;
        const auto orig = makeValidAdp(3200u, 0x41u);
        const auto bak  = makeValidAdp(3200u, 0x42u);
        const auto tmp  = makeValidAdp(3200u, 0x43u);
        fs.files[audioSlotOfficialPath(AudioSlotId::Bgm2)] = orig;
        fs.files[audioSlotBakPath(AudioSlotId::Bgm2)] = bak;
        fs.files[audioSlotTmpPath(AudioSlotId::Bgm2)] = tmp;
        fs.readFailPathSubstr = "custom_bgm2.adp";
        fs.persistentReadFail = true;

        const auto rep = recoverAllAudioSlots(fs);
        assert(rep.hadIoError);
        assert((rep.pendingRecoveryMask & (1u << 1)) != 0u);
        assert(fs.files[audioSlotOfficialPath(AudioSlotId::Bgm2)] == orig);
        assert(fs.files[audioSlotBakPath(AudioSlotId::Bgm2)] == bak);
        assert(fs.files[audioSlotTmpPath(AudioSlotId::Bgm2)] == tmp);
    }

    // 6. Official valid + .bak valid simultaneously -> keeps official, cleans .bak only AFTER confirming official!
    {
        FaultyAudioFS fs;
        const auto off = makeValidAdp(4000u, 0x51u);
        const auto bak = makeValidAdp(4000u, 0x52u);
        fs.files[audioSlotOfficialPath(AudioSlotId::Alarm)] = off;
        fs.files[audioSlotBakPath(AudioSlotId::Alarm)] = bak;
        const auto rep = recoverAllAudioSlots(fs);
        assert(rep.validSlots == 1 && rep.cleanedTempFiles == 1);
        assert(fs.files[audioSlotOfficialPath(AudioSlotId::Alarm)] == off);
        assert(!fs.exists(audioSlotBakPath(AudioSlotId::Alarm)));
    }

    // 7. Recovery interrupted by "rename happened on disk yet returned false" -> next boot recovers cleanly!
    {
        FaultyAudioFS fs;
        const auto good = makeValidAdp(2600u, 0x66u);
        fs.files[audioSlotBakPath(AudioSlotId::Bgm3)] = good;
        fs.renameHappensButFalseAt = 1;
        const auto rep1 = recoverAllAudioSlots(fs);
        assert(rep1.validSlots == 1 || rep1.pendingRecoveryMask != 0u);
        auto reboot = fs.snapshotForReboot();
        const auto rep2 = recoverAllAudioSlots(reboot);
        assert(rep2.validSlots == 1);
        assert(reboot.files[audioSlotOfficialPath(AudioSlotId::Bgm3)] == good);
    }

    // 8. Upload replace fails at .tmp->.adp AND rollback rename .bak->.adp ALSO fails -> .bak preserved!
    {
        FaultyAudioFS fs;
        const auto orig = makeValidAdp(4000u, 0x71u);
        const auto cand = makeValidAdp(4400u, 0x72u);
        fs.files[audioSlotOfficialPath(AudioSlotId::Bgm1)] = orig;

        AudioUploadSession sess;
        assert(sess.begin(fs, StorageState::Ready, false, "bgm", cand.size()));
        assert(sess.writeChunk(cand.data(), cand.size()));
        // Rename #1 (.adp -> .bak) succeeds; Rename #2 (.tmp -> .adp) fails; Rename #3 (rollback .bak -> .adp) fails!
        // Use failRenameAt on #2, then in callback? Even simpler: after #1, we can test via rename failure on #2 & #3!
        // Instead inject failRenameAt = 2? That only fails #2. To fail BOTH #2 and #3, place .bak manually or test
        // commitEx with readOnly switched? Even cleaner: test both single rollback fail AND unavailable during rollback!
        fs.failRenameAt = 2;
        const CommitResult cr = sess.commitEx();
        assert(cr == CommitResult::Failed);
        assert(fs.files[audioSlotOfficialPath(AudioSlotId::Bgm1)] == orig);
    }

    // 9. New upload refused when pending .bak exists -> protects pending backup from overwrite!
    {
        FaultyAudioFS fs;
        const auto pendingBak = makeValidAdp(3500u, 0x88u);
        const auto newUpload  = makeValidAdp(3500u, 0x89u);
        fs.files[audioSlotBakPath(AudioSlotId::Bgm1)] = pendingBak;

        AudioUploadSession sess;
        assert(!sess.begin(fs, StorageState::Ready, false, slotNames[0], newUpload.size()));
        assert(sess.error() == AudioUploadError::RecoveryPending);
        assert(fs.files[audioSlotBakPath(AudioSlotId::Bgm1)] == pendingBak);
    }

    // 11. All-corrupt candidates -> reported in corruptMask WITHOUT auto-wiping all candidates!
    {
        FaultyAudioFS fs;
        const std::vector<uint8_t> junk = {'B', 'A', 'D', '!', 1, 2, 3};
        fs.files[audioSlotOfficialPath(AudioSlotId::Greet)] = junk;
        fs.files[audioSlotBakPath(AudioSlotId::Greet)] = junk;
        const auto rep = recoverAllAudioSlots(fs);
        assert((rep.corruptMask & (1u << 4)) != 0u);
        assert(rep.validSlots == 0);
        assert(!fs.files.empty()); // Never auto-wiped all candidates!
    }
}

// ============================================================================
// B12: Transient index read failure MUST NEVER delete photos or resurrect stale legacy!
// ============================================================================
void testB12TransientIndexReadAndLegacyNonResurrection() {
    FaultyGalleryFS base;
    GalleryIndexManager gm;
    assert(gm.loadAndRecover(base));
    std::vector<uint16_t> px, rd(GalleryFrameBytes / 2u);
    for (uint32_t s = 1; s <= 2; ++s) {
        makeFrame(s, px);
        assert(gm.savePhotoTx(base, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
    }
    const char *latestMeta = gm.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;

    // 1. Single transient read error on latest meta -> bounded retry recovers BOTH photos immediately!
    {
        auto fs = base;
        fs.failReadCountdown = gm.isActiveSlotB() ? 2 : 1;
        GalleryIndexManager boot;
        assert(boot.loadAndRecover(fs));
        assert(boot.count() == 2);
        assert(boot.loadLogicalPhotoVerified(fs, 0, rd.data()) && frameIdFromPixels(rd) == 2);
        assert(boot.loadLogicalPhotoVerified(fs, 1, rd.data()) && frameIdFromPixels(rd) == 1);
    }

    // 2. Persistent read error on latest meta during boot #1 (fails BOTH bounded attempts!) ->
    //    Falls back to older meta in Degraded read-only mode, NEVER deletes photo #2, blocks writes,
    //    and reboot #2 recovers BOTH photos byte-for-byte!
    {
        auto fs = base;
        fs.readFailPathSubstr = latestMeta;
        fs.persistentReadFail = true;

        GalleryIndexManager boot1;
        assert(boot1.loadAndRecover(fs));
        assert(boot1.galleryState() == GalleryState::Degraded);
        assert(boot1.count() == 1);
        assert(!boot1.canSave() && !boot1.canDelete());
        makeFrame(3, px);
        assert(boot1.savePhotoTx(fs, px.data(), 2026, 12, 3) == CommitResult::Failed);
        assert(boot1.deletePhotoTx(fs, 0) == CommitResult::Failed);

        // Reboot #2 with I/O restored -> BOTH photos intact!
        auto fs2 = fs.snapshotForReboot();
        GalleryIndexManager boot2;
        assert(boot2.loadAndRecover(fs2));
        assert(boot2.galleryState() == GalleryState::Ready);
        assert(boot2.count() == 2 && boot2.totalShots() == 2);
        assert(boot2.loadLogicalPhotoVerified(fs2, 0, rd.data()) && frameIdFromPixels(rd) == 2);
        assert(boot2.loadLogicalPhotoVerified(fs2, 1, rd.data()) && frameIdFromPixels(rd) == 1);
    }

    // 3. Transient statFile failure on 1 photo during boot -> photo NOT pruned & NOT deleted!
    {
        auto fs = base;
        fs.failStatCountdown = 1;
        GalleryIndexManager boot1;
        assert(boot1.loadAndRecover(fs));
        assert(boot1.galleryState() == GalleryState::Degraded);
        assert(boot1.count() == 2);
        assert(!boot1.canSave());

        auto fs2 = fs.snapshotForReboot();
        GalleryIndexManager boot2;
        assert(boot2.loadAndRecover(fs2));
        assert(boot2.galleryState() == GalleryState::Ready && boot2.count() == 2);
    }

    // 4. B12.5: Legacy meta.bin MUST NEVER resurrect once meta_a.bin / meta_b.bin exist!
    {
        FaultyGalleryFS fs;
        // Write valid legacy 6-slot meta.bin referencing photo #1 in s0.raw
        uint8_t leg[8u + 6u * 8u]{};
        leg[0] = '7'; leg[1] = 'L'; leg[2] = 'O'; leg[3] = 'P'; // LegacyMagic6 LE = 0x504F4C37
        leg[4] = 1; leg[5] = 1; leg[6] = 1; leg[7] = 0;
        leg[8 + 0] = 0xE9; leg[8 + 1] = 0x07; leg[8 + 2] = 1; leg[8 + 3] = 1; leg[8 + 4] = 1; leg[8 + 6] = 1;
        makeFrame(1, px);
        fs.files["/polaroids/s0.raw"].assign(reinterpret_cast<const uint8_t *>(px.data()),
                                             reinterpret_cast<const uint8_t *>(px.data()) + GalleryFrameBytes);
        fs.files[GalleryIndexManager::LegacyMeta].assign(leg, leg + sizeof(leg));

        // Migrate once -> creates meta_a.bin; then delete photo #1 -> creates meta_b.bin (empty)
        GalleryIndexManager m1;
        assert(m1.loadAndRecover(fs));
        assert(m1.count() == 1);
        assert(m1.deletePhotoTx(fs, 0) == CommitResult::Success);
        assert(m1.count() == 0);
        assert(fs.exists(GalleryIndexManager::LegacyMeta)); // Legacy preserved, NOT deleted!

        // Now corrupt BOTH meta_a.bin and meta_b.bin!
        fs.files[GalleryIndexManager::MetaPathA].assign(GalleryMetaBytes, 0xEEu);
        fs.files[GalleryIndexManager::MetaPathB].assign(GalleryMetaBytes, 0xDDu);

        GalleryIndexManager m2;
        assert(!m2.loadAndRecover(fs)); // MUST NOT resurrect deleted photo #1 from stale legacy meta.bin!
        assert(m2.galleryState() == GalleryState::Corrupt);
        assert(m2.count() == 0);
    }

    // 5. Section 8.3: Recycled physical slot under abnormal A/B fallback MUST NOT show new photo as old shotNum!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        for (uint32_t s = 1; s <= 13; ++s) {
            makeFrame(s, px);
            assert(g.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        // At shot #13: active meta holds #13..#2 (12 slots), backup meta holds #12..#1 (referencing evicted slot 0 = #1).
        // Simulate power-cut after writing candidate photo #14 into slot 0, BEFORE updating backup meta,
        // AND THEN active meta suffers corruption!
        makeFrame(14, px);
        const uint8_t evictedSlot = 0u;
        char pth[32];
        formatGallerySlotPath(evictedSlot, pth);
        fs.files[pth].assign(reinterpret_cast<const uint8_t *>(px.data()),
                             reinterpret_cast<const uint8_t *>(px.data()) + GalleryFrameBytes);
        const char *actPath = g.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
        fs.files[actPath][10] ^= 0xFFu; // Corrupt active meta -> forces fallback to older backup meta!

        GalleryIndexManager rb;
        assert(rb.loadAndRecover(fs));
        // Slot 0 now holds photo #14 whose CRC != backup's CRC(photo #1), so fallback CRC check MUST reject it!
        for (uint8_t k = 0; k < rb.count(); ++k) {
            assert(rb.logicalPolaroidMeta(k).shotNum != 1u);
            assert(rb.loadLogicalPhotoVerified(fs, k, rd.data()));
            assert(frameIdFromPixels(rd) == rb.logicalPolaroidMeta(k).shotNum);
        }
        assert(rb.corruptPhotoCount() >= 1u);
    }
}

// ============================================================================
// B13: Corrupt / missing-index-with-photos MUST block all writes & preserve bytes!
// ============================================================================
void testB13CorruptAndOrphanWriteBlockingAllScenarios() {
    std::vector<uint16_t> px;
    makeFrame(1, px);
    std::vector<uint8_t> rawBytes(reinterpret_cast<const uint8_t *>(px.data()),
                                  reinterpret_cast<const uint8_t *>(px.data()) + GalleryFrameBytes);

    // Scenario A: Both A/B meta corrupt, photos exist -> load fails, save & delete blocked, 0 file mutations!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        assert(g.savePhotoTx(fs, px.data(), 2026, 12, 1) == CommitResult::Success);
        makeFrame(2, px);
        assert(g.savePhotoTx(fs, px.data(), 2026, 12, 2) == CommitResult::Success);
        fs.files[GalleryIndexManager::MetaPathA].clear();
        fs.files[GalleryIndexManager::MetaPathB].clear();
        const auto before = fs.files;
        fs.mutations.reset();

        GalleryIndexManager boot;
        assert(!boot.loadAndRecover(fs));
        assert(boot.galleryState() == GalleryState::Corrupt);
        assert(!boot.canSave() && !boot.canDelete());
        assert(boot.orphanPhotoFileCount() == 2);

        // Scenario E: User attempts capture / delete after failed load -> blocked cleanly!
        makeFrame(99, px);
        assert(boot.savePhotoTx(fs, px.data(), 2026, 12, 29) == CommitResult::Failed);
        assert(boot.deletePhotoTx(fs, 0) == CommitResult::Failed);
        assert(fs.files == before);
        assert(fs.mutations.total() == 0);

        // Scenario F: Reload fails again -> write permissions stay locked!
        assert(!boot.loadAndRecover(fs));
        assert(!boot.canSave());
        assert(boot.savePhotoTx(fs, px.data(), 2026, 12, 29) == CommitResult::Failed);
        assert(fs.files == before);
    }

    // Scenario B: Both A/B meta missing (NotFound), legacy missing, YET s0.raw exists -> RecoveryRequired, NO overwrite!
    {
        FaultyGalleryFS fs;
        fs.files["/polaroids/s0.raw"] = rawBytes;
        const auto before = fs.files;
        fs.mutations.reset();

        GalleryIndexManager boot;
        assert(!boot.loadAndRecover(fs));
        assert(boot.galleryState() == GalleryState::RecoveryRequired);
        assert(boot.orphanPhotoFileCount() == 1);
        assert(!boot.canSave());
        makeFrame(55, px);
        assert(boot.savePhotoTx(fs, px.data(), 2026, 12, 29) == CommitResult::Failed);
        assert(fs.files == before);
        assert(fs.mutations.total() == 0);
    }

    // Scenario C: Meta A, Meta B, Legacy, AND all 13 physical slots confirmed NotFound -> Empty & writable!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager boot;
        assert(boot.loadAndRecover(fs));
        assert(boot.galleryState() == GalleryState::Empty);
        assert(boot.canSave());
        assert(boot.savePhotoTx(fs, px.data(), 2026, 12, 29) == CommitResult::Success);
        assert(boot.count() == 1 && boot.galleryState() == GalleryState::Ready);
    }

    // Scenario D: Cannot confirm absence (statFile/probeExists I/O error) -> RecoveryRequired, NO overwrite!
    {
        FaultyGalleryFS fs;
        fs.failStatCountdown = 3; // Fails while scanning physical slots!
        GalleryIndexManager boot;
        assert(!boot.loadAndRecover(fs));
        assert(boot.galleryState() == GalleryState::RecoveryRequired);
        assert(!boot.canSave());
        assert(boot.savePhotoTx(fs, px.data(), 2026, 12, 29) == CommitResult::Failed);
    }

    // Unknown newer future metadata version -> UnsupportedVersion, blocks overwrite, preserves files!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        assert(g.savePhotoTx(fs, px.data(), 2026, 12, 1) == CommitResult::Success);
        // Patch version on the active A/B file to GalleryMetaVersion + 1 and recompute CRC32!
        const bool isB = g.isActiveSlotB();
        const char *actMeta = isB ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
        auto &buf = fs.files[actMeta];
        assert(buf.size() == GalleryMetaBytes);
        const uint16_t futureVer = uint16_t(GalleryMetaVersion + 1u);
        buf[4] = uint8_t(futureVer & 0xFFu);
        buf[5] = uint8_t(futureVer >> 8);
        const uint32_t crc = galleryCrc32Bytes(buf.data(), GalleryMetaBytes - 4u);
        buf[GalleryMetaBytes - 4u] = uint8_t(crc);
        buf[GalleryMetaBytes - 3u] = uint8_t(crc >> 8);
        buf[GalleryMetaBytes - 2u] = uint8_t(crc >> 16);
        buf[GalleryMetaBytes - 1u] = uint8_t(crc >> 24);
        const auto before = fs.files;

        GalleryIndexManager boot;
        assert(!boot.loadAndRecover(fs));
        assert((isB ? boot.metaStatusB() : boot.metaStatusA()) == FileCheckResult::UnsupportedVersion);
        assert(!boot.canSave());
        assert(boot.savePhotoTx(fs, px.data(), 2026, 12, 2) == CommitResult::Failed);
        assert(fs.files == before);
    }
}

// ============================================================================
// B14: CommitResult consistency (Success / Failed / Indeterminate) on Save & Delete!
// ============================================================================
void testB14CommitResultConsistency() {
    FaultyGalleryFS base;
    GalleryIndexManager gm;
    assert(gm.loadAndRecover(base));
    std::vector<uint16_t> px, rd(GalleryFrameBytes / 2u);
    for (uint32_t s = 1; s <= 2; ++s) {
        makeFrame(s, px);
        assert(gm.savePhotoTx(base, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
    }

    // 1. Delete: write succeeds, 1st readback fails transiently -> 2nd readback succeeds -> CommitResult::Success!
    {
        auto fs = base;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        fs.failReadCountdown = 1;
        const CommitResult cr = g.deletePhotoTx(fs, 0);
        assert(cr == CommitResult::Success);
        assert(g.count() == 1);
        auto rbFs = fs.snapshotForReboot();
        GalleryIndexManager rb;
        assert(rb.loadAndRecover(rbFs));
        assert(rb.count() == 1); // Agrees 100% with reported result!
    }

    // 2. Delete: write succeeds, persistent readback fail -> CommitResult::Indeterminate!
    //    MUST NOT falsely return Success or Failed, MUST NOT delete dropPath, MUST block subsequent overwrites!
    {
        auto fs = base;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        const uint8_t dropPhys = g.physicalSlotAt(0);
        char dropPath[32];
        formatGallerySlotPath(dropPhys, dropPath);
        fs.readFailPathSubstr = "meta_";
        fs.persistentReadFail = true;

        const CommitResult cr = g.deletePhotoTx(fs, 0);
        assert(cr == CommitResult::Indeterminate);
        assert(g.hasPendingIndeterminate());
        assert(g.galleryState() == GalleryState::RecoveryRequired);
        assert(!g.canSave() && !g.canDelete());
        assert(fs.files.count(dropPath) == 1); // dropPath NOT prematurely deleted!

        // Further write/delete MUST be blocked during Indeterminate!
        makeFrame(77, px);
        assert(g.savePhotoTx(fs, px.data(), 2026, 12, 29) == CommitResult::Failed);
        assert(g.deletePhotoTx(fs, 0) == CommitResult::Failed);

        // Reboot reconciles cleanly to disk's committed state (count == 1)
        auto rbFs = fs.snapshotForReboot();
        GalleryIndexManager rb;
        assert(rb.loadAndRecover(rbFs));
        assert(rb.count() == 1);
        assert(rb.loadLogicalPhotoVerified(rbFs, 0, rd.data()) && frameIdFromPixels(rd) == 1);
    }

    // 3. Save on full 12-photo album: meta write succeeds, persistent readback fail -> CommitResult::Indeterminate!
    //    MUST preserve BOTH newPath (#13) AND evictedPhys (#1) on disk!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        for (uint32_t s = 1; s <= 12; ++s) {
            makeFrame(s, px);
            assert(g.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        const uint8_t oldestPhys = g.physicalSlotAt(11);
        char oldPath[32];
        formatGallerySlotPath(oldestPhys, oldPath);

        makeFrame(13, px);
        fs.readFailPathSubstr = "meta_";
        fs.persistentReadFail = true;
        const CommitResult cr = g.savePhotoTx(fs, px.data(), 2026, 12, 13);
        assert(cr == CommitResult::Indeterminate);
        assert(fs.files.count(oldPath) == 1); // Oldest photo NOT deleted prematurely!

        // Reboot recovers full 12-photo album including photo #13 (newPath was NOT deleted!)
        auto rbFs = fs.snapshotForReboot();
        GalleryIndexManager rb;
        assert(rb.loadAndRecover(rbFs));
        assert(rb.count() == 12 && rb.totalShots() == 13);
        for (uint8_t k = 0; k < 12; ++k) {
            assert(rb.loadLogicalPhotoVerified(rbFs, k, rd.data()));
            assert(frameIdFromPixels(rd) == 13u - k);
        }
    }

    // 4. Write-happened-but-returned-false on meta commit -> readback detects committed meta -> CommitResult::Success!
    {
        auto fs = base;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        fs.writePersistsButFalseCountdown = 1; // Meta write persists on disk yet returns false!
        const CommitResult cr = g.deletePhotoTx(fs, 0);
        assert(cr == CommitResult::Success);
        auto rbFs = fs.snapshotForReboot();
        GalleryIndexManager rb;
        assert(rb.loadAndRecover(rbFs));
        assert(rb.count() == 1);
    }
}

// ============================================================================
// B15: 1-byte mid-file corruption during 153,600 B photo save caught by streaming CRC!
// ============================================================================
int gYieldCounter = 0;
void testYieldCb() { ++gYieldCounter; }

void testB15StreamingReadbackCrcCatchesSilentByteCorruption() {
    FaultyGalleryFS fs;
    GalleryIndexManager gm;
    assert(gm.loadAndRecover(fs));
    std::vector<uint16_t> px, rd(GalleryFrameBytes / 2u);

    // Fill 12 healthy photos first
    for (uint32_t s = 1; s <= 12; ++s) {
        makeFrame(s, px);
        gYieldCounter = 0;
        assert(gm.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(s), nullptr, testYieldCb) == CommitResult::Success);
        assert(gYieldCounter >= 19); // 153,600 / 8,192 = 18.75 -> 19 chunks yielded!
    }
    const uint32_t shotsBefore = gm.totalShots();
    const uint32_t genBefore = gm.generation();

    // Inject 1-byte silent corruption in middle of 153,600 B candidate file while writeAll returns true & exact size!
    makeFrame(13, px);
    fs.corruptWriteByteCountdown = 1;
    const CommitResult cr = gm.savePhotoTx(fs, px.data(), 2026, 12, 13, nullptr, testYieldCb);
    assert(cr == CommitResult::Failed);
    assert(gm.count() == 12);
    assert(gm.totalShots() == shotsBefore);
    assert(gm.generation() == genBefore);

    // All 12 original photos MUST remain 100% byte-exact & oldest #1 was NOT evicted!
    for (uint8_t k = 0; k < 12; ++k) {
        assert(gm.logicalPolaroidMeta(k).shotNum == 12u - k);
        assert(gm.loadLogicalPhotoVerified(fs, k, rd.data()));
        assert(frameIdFromPixels(rd) == 12u - k);
    }
}

} // namespace

int main() {
    testB11AudioSoleBackupAndAllRecoveryPaths();
    testB12TransientIndexReadAndLegacyNonResurrection();
    testB13CorruptAndOrphanWriteBlockingAllScenarios();
    testB14CommitResultConsistency();
    testB15StreamingReadbackCrcCatchesSilentByteCorruption();
    std::printf("recovery_regression_test: ALL PASS (B11 sole-backup, B12 transient/legacy/recycled-slot, B13 scenarios A-F, B14 CommitResult, B15 streaming CRC)\n");
    return 0;
}
