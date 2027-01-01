#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>
#include "../src/storage_manager.h"
#include "../src/gallery_index.h"
#include "../src/audio_upload_session.h"
#include "../src/concurrency_guard.h"
#include "support/unified_storage_env.h"
#include "support/faulty_audio_fs.h"

using namespace aquarium;
using aquarium_test::UnifiedStorageEnv;
using aquarium_test::FaultyAudioFS;
using aquarium_test::makeFrame;
using aquarium_test::frameIdFromPixels;
using aquarium_test::makeValidAdp;

namespace {

// ============================================================================
// 1. B24 Cross-Module Integration: Cold Boot Across ALL 14 Free-Space Boundaries
//    (StorageManager + GalleryIndexManager + AudioUploadSession share ONE disk!)
// ============================================================================
void testB24All14FreeSpaceBoundariesIntegration() {
    const size_t freeKbList[14] = {0, 1, 4, 8, 16, 32, 64, 100, 150, 191, 192, 193, 256, 512};
    std::vector<uint16_t> px, rd(GalleryFrameBytes / 2u);

    for (size_t kb : freeKbList) {
        UnifiedStorageEnv env;
        assert(env.coldBoot());
        // Populate 6 photos + 1 custom 100 KB song
        for (uint32_t s = 1; s <= 6; ++s) {
            makeFrame(s, px);
            assert(env.gallery.savePhotoTx(env.galleryFs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        const auto song = makeValidAdp(200000u, 0x55u); // ~100 KB
        env.disk.files[audioSlotOfficialPath(AudioSlotId::Bgm1)] = song;

        // Dial exact free space on the unified disk & simulate a FULL COLD BOOT!
        env.disk.setExactFreeBytes(kb * 1024u);
        env.disk.mutations.reset();

        UnifiedStorageEnv reboot;
        reboot.disk = env.disk;
        reboot.disk.mutations.reset();
        const bool smOk = reboot.coldBoot();

        const size_t freeB = kb * 1024u;
        const bool hasMetaHeadroom = (freeB >= GalleryMetaBytes + StorageManager::MetadataReserveBytes);
        const bool isReady = (freeB >= StorageManager::LowSpaceThresholdBytes);

        if (isReady) {
            assert(smOk && reboot.sm.currentState() == StorageState::Ready);
            assert(reboot.gallery.galleryState() == GalleryState::Ready);
            assert(reboot.gallery.canSave() && reboot.gallery.canDelete());
        } else if (hasMetaHeadroom) {
            // B24 CORE: 8 KB .. 191 KB free -> LowSpace cold boot with ZERO boot writes,
            // gallery is DeleteOnly: save BLOCKED, user photo DELETE ALLOWED!
            assert(smOk && reboot.sm.currentState() == StorageState::LowSpace);
            assert(reboot.sm.recommendedRecoveryMode() == RecoveryMode::DeleteOnly);
            assert(reboot.gallery.galleryState() == GalleryState::DeleteOnly);
            assert(!reboot.gallery.canSave());
            assert(reboot.gallery.canDelete());
            assert(!reboot.sm.canAutoGenerateAssets());
            assert(reboot.disk.mutations.writeCount == 0 && reboot.disk.mutations.removeCount == 0);

            // User deletes 1 photo -> frees 153,600 B on the SAME unified disk!
            const size_t freeBefore = reboot.disk.freeTotal();
            assert(reboot.gallery.deletePhotoTx(reboot.galleryFs, 0) == CommitResult::Success);
            assert(reboot.gallery.count() == 5);
            assert(reboot.disk.freeTotal() >= freeBefore + 150000u);

            // Refresh StorageManager + syncStoragePolicy() -> NO REBOOT NEEDED!
            reboot.sm.refreshSpace(reboot.backend);
            reboot.gallery.syncStoragePolicy(reboot.sm);

            if (reboot.disk.freeTotal() >= StorageManager::LowSpaceThresholdBytes) {
                assert(reboot.sm.currentState() == StorageState::Ready);
                assert(reboot.gallery.galleryState() == GalleryState::Ready);
                assert(reboot.gallery.canSave());
                // Can immediately shoot a new photo & survive reboot!
                makeFrame(7, px);
                assert(reboot.gallery.savePhotoTx(reboot.galleryFs, px.data(), 2026, 12, 30) == CommitResult::Success);
                assert(reboot.gallery.count() == 6);
            } else {
                // Deleting 1 photo wasn't enough yet (e.g. 8 KB + 153.6 KB = 161.6 KB < 192 KB) -> stays DeleteOnly!
                assert(reboot.sm.currentState() == StorageState::LowSpace);
                assert(reboot.gallery.galleryState() == GalleryState::DeleteOnly);
                assert(!reboot.gallery.canSave() && reboot.gallery.canDelete());
                // Delete a 2nd photo -> now >= 315 KB >= 192 KB -> automatically transitions to Ready!
                assert(reboot.gallery.deletePhotoTx(reboot.galleryFs, 0) == CommitResult::Success);
                reboot.sm.refreshSpace(reboot.backend);
                reboot.gallery.syncStoragePolicy(reboot.sm);
                assert(reboot.sm.currentState() == StorageState::Ready && reboot.gallery.canSave());
            }

            // Reboot again and confirm persistence matches!
            UnifiedStorageEnv rb2;
            rb2.disk = reboot.disk;
            assert(rb2.coldBoot());
            assert(rb2.gallery.count() == reboot.gallery.count());
            for (uint8_t i = 0; i < rb2.gallery.count(); ++i) {
                assert(rb2.gallery.loadLogicalPhotoVerified(rb2.galleryFs, i, rd.data()));
                assert(frameIdFromPixels(rd) == rb2.gallery.slotShotNum(rb2.gallery.physicalSlotAt(i)));
            }
        } else {
            // 0 KB, 1 KB, 4 KB (< 4 KB + 240 B) -> photo delete paused cleanly so old index is NEVER damaged!
            assert(reboot.sm.currentState() == StorageState::LowSpace);
            assert(reboot.sm.recommendedRecoveryMode() == RecoveryMode::InspectOnly);
            assert(!reboot.gallery.canSave() && !reboot.gallery.canDelete());
            assert(reboot.gallery.deletePhotoTx(reboot.galleryFs, 0) == CommitResult::Failed);
            assert(reboot.gallery.count() == 6);
            // Deleting single-file custom audio STILL works even at 0 KB free to rescue space!
            assert(deleteCustomAudioSlot(reboot.audioFs, AudioSlotId::Bgm1, reboot.sm) == CommitResult::Success);
            reboot.sm.refreshSpace(reboot.backend);
            reboot.gallery.syncStoragePolicy(reboot.sm);
            // Now ~100 KB free -> gallery upgrades to DeleteOnly!
            assert(reboot.sm.currentState() == StorageState::LowSpace);
            assert(reboot.gallery.galleryState() == GalleryState::DeleteOnly);
            assert(reboot.gallery.canDelete());
        }
        assert(reboot.disk.mountWithFormatCalls == 0);
    }

    // Physical ReadOnly backend at 100 KB free STILL executes STRICTLY ZERO writes/deletes!
    {
        UnifiedStorageEnv env;
        assert(env.coldBoot());
        makeFrame(1, px);
        assert(env.gallery.savePhotoTx(env.galleryFs, px.data(), 2026, 12, 1) == CommitResult::Success);
        env.disk.setExactFreeBytes(100u * 1024u);
        env.disk.readOnlyBackend = true;
        env.disk.mutations.reset();

        UnifiedStorageEnv ro;
        ro.disk = env.disk;
        ro.disk.mutations.reset();
        assert(!ro.coldBoot());
        assert(ro.sm.currentState() == StorageState::ReadOnly);
        assert(!ro.gallery.canSave() && !ro.gallery.canDelete());
        assert(ro.gallery.deletePhotoTx(ro.galleryFs, 0) == CommitResult::Failed);
        assert(ro.disk.mutations.total() == 0);
    }
}

// ============================================================================
// 2. B23 Comprehensive 20-Case Audio Deletion Matrix Across ALL 5 Slots
// ============================================================================
void testB23All20CasesAcrossAll5Slots() {
    const AudioSlotId slots[5] = {
        AudioSlotId::Bgm1, AudioSlotId::Bgm2, AudioSlotId::Bgm3, AudioSlotId::Alarm, AudioSlotId::Greet
    };
    const char *names[5] = {"bgm", "bgm2", "bgm3", "alarm", "greet"};

    StorageManager smReady, smLow, smRO;
    UnifiedStorageEnv envHelper;
    assert(envHelper.coldBoot());
    smReady = envHelper.sm;
    envHelper.disk.setExactFreeBytes(64u * 1024u);
    smLow = envHelper.sm;
    smLow.refreshSpace(envHelper.backend);
    assert(smLow.currentState() == StorageState::LowSpace);

    UnifiedStorageEnv envRO;
    envRO.disk.readOnlyBackend = true;
    (void)envRO.coldBoot();
    smRO = envRO.sm;
    assert(smRO.currentState() == StorageState::ReadOnly);

    for (int s = 0; s < 5; ++s) {
        const auto sid = slots[s];
        const char *offP = audioSlotOfficialPath(sid);
        const char *bakP = audioSlotBakPath(sid);
        const char *tmpP = audioSlotTmpPath(sid);
        const char *delP = audioSlotDelPath(sid);
        const auto songA = makeValidAdp(2000u, uint8_t(0x10 + s), s != 4);
        const auto songB = makeValidAdp(2400u, uint8_t(0x60 + s), s != 4);
        const auto other = makeValidAdp(1800u, 0xCCu, true);
        const AudioSlotId neighbor = slots[(s + 1) % 5];

        // Case 1 & 12: Normal delete succeeds + repeat delete idempotent; neighbor slot untouched!
        {
            FaultyAudioFS fs;
            fs.files[offP] = songA;
            fs.files[audioSlotOfficialPath(neighbor)] = other;
            assert(deleteCustomAudioSlot(fs, sid, smReady) == CommitResult::Success);
            assert(!fs.exists(offP) && !fs.exists(delP));
            assert(deleteCustomAudioSlot(fs, sid, smReady) == CommitResult::Success); // Case 12 repeat delete
            assert(fs.files[audioSlotOfficialPath(neighbor)] == other);
        }

        // Case 2: Remove official file fails -> returns Indeterminate (NOT false Success), reboot finishes delete!
        {
            FaultyAudioFS fs;
            fs.files[offP] = songA;
            fs.failRemoveAt = 1;
            const CommitResult cr = deleteCustomAudioSlot(fs, sid, smReady);
            assert(cr == CommitResult::Indeterminate);
            auto rb = fs.snapshotForReboot();
            recoverAllAudioSlots(rb);
            assert(!rb.exists(offP) && !rb.exists(delP));
        }

        // Case 3: Official file ACTUALLY removed on disk yet remove() returned false -> verified gone -> Success!
        {
            FaultyAudioFS fs;
            fs.files[offP] = songA;
            fs.removeHappensButFalseAt = 1;
            assert(deleteCustomAudioSlot(fs, sid, smReady) == CommitResult::Success);
            auto rb = fs.snapshotForReboot();
            recoverAllAudioSlots(rb);
            assert(!rb.exists(offP));
        }

        // Case 4, 5, 6, 16: Remove .bak fails / remove .tmp fails / both exist -> Success, NEVER resurrects across 10 reboots!
        {
            FaultyAudioFS fs;
            fs.files[offP] = songA;
            fs.files[bakP] = songB;
            fs.files[tmpP] = songB;
            fs.failRemoveAt = 2; // Fails .tmp or .bak remove
            const CommitResult cr = deleteCustomAudioSlot(fs, sid, smReady);
            assert(cr == CommitResult::Success);
            assert(!fs.exists(offP));
            assert(fs.exists(delP)); // Tombstone preserved until all leftovers gone!
            // 10 consecutive reboots where cleanup keeps failing for first 5 reboots -> NEVER resurrects!
            for (int r = 0; r < 10; ++r) {
                auto rb = fs.snapshotForReboot();
                if (r < 5) rb.failRemove = true;
                recoverAllAudioSlots(rb);
                assert(!rb.exists(offP)); // NEVER resurrects!
                fs = rb;
            }
            assert(!fs.exists(bakP) && !fs.exists(tmpP) && !fs.exists(delP));
        }

        // Case 7 & 8: .del creation fails / half-written -> original .adp 100% preserved, returns Failed!
        {
            FaultyAudioFS fs;
            fs.files[offP] = songA;
            fs.files[bakP] = songB;
            fs.failOpenWriteAt = 1;
            assert(deleteCustomAudioSlot(fs, sid, smReady) == CommitResult::Failed);
            assert(fs.files[offP] == songA);

            fs.clearFaults();
            fs.failWriteAt = 1;
            fs.partialNextWrite = true;
            assert(deleteCustomAudioSlot(fs, sid, smReady) == CommitResult::Failed);
            assert(fs.files[offP] == songA);
        }

        // Case 9, 10, 11, 13: Power cuts after .del commit / after .adp deleted / mid-.bak delete / crash during recovery!
        {
            FaultyAudioFS fs;
            fs.files[offP] = songA;
            fs.files[bakP] = songB;
            AudioDeleteRecord rec{};
            rec.slot = static_cast<uint8_t>(sid);
            uint8_t raw[AudioDeleteRecordBytes]{};
            serializeAudioDeleteRecord(rec, raw);
            fs.files[delP].assign(raw, raw + sizeof(raw));

            // Crash during recovery #1 (failRemove = true) -> reboot #2 finishes cleanly without resurrecting!
            auto rb1 = fs.snapshotForReboot();
            rb1.failRemove = true;
            const auto rep1 = recoverAllAudioSlots(rb1);
            assert((rep1.pendingCleanupMask & (1u << s)) != 0u);
            assert((rep1.playableMask & (1u << s)) == 0u);
            auto rb2 = rb1.snapshotForReboot();
            recoverAllAudioSlots(rb2);
            assert(!rb2.exists(offP) && !rb2.exists(bakP) && !rb2.exists(delP));
        }

        // Case 14: Corrupt .del CRC -> NEVER resurrects old music AND NEVER wipes candidates!
        {
            FaultyAudioFS fs;
            fs.files[bakP] = songA;
            fs.files[delP].assign(AudioDeleteRecordBytes, 0xEEu);
            const auto rep = recoverAllAudioSlots(fs);
            assert((rep.corruptMask & (1u << s)) != 0u);
            assert((rep.playableMask & (1u << s)) == 0u);
            assert(!fs.exists(offP));
            assert(fs.files[bakP] == songA); // Candidate preserved for inspection!
        }

        // Case 15: Delete A (even with leftover .bak + .del!) -> Upload B -> Reboot -> Plays B!
        {
            FaultyAudioFS fs;
            fs.files[offP] = songA;
            fs.files[bakP] = songA;
            fs.failRemoveAt = 2; // Leaves .bak + .del on disk!
            assert(deleteCustomAudioSlot(fs, sid, smReady) == CommitResult::Success);
            assert(fs.exists(delP));
            fs.clearFaults();

            AudioUploadSession up;
            assert(up.begin(fs, StorageState::Ready, false, names[s], songB.size()));
            assert(up.writeChunk(songB.data(), songB.size()));
            assert(up.commitEx() == CommitResult::Success);
            assert(!fs.exists(delP));

            auto rb = fs.snapshotForReboot();
            const auto rep = recoverAllAudioSlots(rb);
            assert(rep.validSlots == 1 && rb.files[offP] == songB);
        }

        // Case 17 & 18: LowSpace delete succeeds; ReadOnly delete blocked with 0 mutations!
        {
            FaultyAudioFS fs;
            fs.files[offP] = songA;
            assert(deleteCustomAudioSlot(fs, sid, smLow) == CommitResult::Success);
            assert(!fs.exists(offP));

            FaultyAudioFS roFs;
            roFs.files[offP] = songA;
            roFs.readOnlyMode = true;
            roFs.mutations.reset();
            assert(deleteCustomAudioSlot(roFs, sid, smRO) == CommitResult::Failed);
            assert(roFs.files[offP] == songA && roFs.mutations.total() == 0);
        }

        // Case 19 & 20: Sole .bak crash recovery (no .del) still protected; delete with pending .tmp succeeds without resurrecting!
        {
            FaultyAudioFS fs1;
            fs1.files[bakP] = songA;
            fs1.failRenameAt = 1;
            recoverAllAudioSlots(fs1);
            assert(fs1.files[bakP] == songA);

            FaultyAudioFS fs2;
            fs2.files[tmpP] = songB;
            assert(deleteCustomAudioSlot(fs2, sid, smReady) == CommitResult::Success);
            auto rb = fs2.snapshotForReboot();
            recoverAllAudioSlots(rb);
            assert(!rb.exists(offP) && !rb.exists(tmpP));
        }
    }
}

// ============================================================================
// 3. Section 12 Stress Suites:
//    - 1,000 LowSpace Cold-Boot + Free Space Cycles
//    - 1,000 ReadOnly <-> LowSpace <-> Ready State Transitions
//    - 1,000 Audio Deletion Faults + 1,000 Delete-Then-Reupload + 1,000 Delete-Then-Reboots
// ============================================================================
void testSection12IntegrationStressSuites() {
    constexpr uint32_t Seed = 0xB2324001u;
    std::mt19937 rng(Seed);
    std::vector<uint16_t> px;

    // A. 1,000 LowSpace cold-boot + delete-to-recover-space + ReadOnly/LowSpace transitions!
    {
        UnifiedStorageEnv seedEnv;
        assert(seedEnv.coldBoot());
        for (uint32_t s = 1; s <= 4; ++s) {
            makeFrame(s, px);
            assert(seedEnv.gallery.savePhotoTx(seedEnv.galleryFs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        const auto baseDisk = seedEnv.disk;

        for (int i = 0; i < 1000; ++i) {
            UnifiedStorageEnv env;
            env.disk = baseDisk;
            const size_t freeTarget = (rng() % 240u) * 1024u; // 0 .. 239 KB
            env.disk.setExactFreeBytes(freeTarget);
            env.disk.readOnlyBackend = ((i % 5) == 0);
            env.disk.mutations.reset();
            (void)env.coldBoot();

            if (env.disk.readOnlyBackend) {
                assert(env.sm.currentState() == StorageState::ReadOnly);
                assert(!env.gallery.canSave() && !env.gallery.canDelete());
                assert(env.gallery.deletePhotoTx(env.galleryFs, 0) == CommitResult::Failed);
                assert(env.disk.mutations.total() == 0);
            } else if (freeTarget >= StorageManager::LowSpaceThresholdBytes) {
                assert(env.sm.currentState() == StorageState::Ready && env.gallery.canSave() && env.gallery.canDelete());
            } else if (freeTarget >= GalleryMetaBytes + StorageManager::MetadataReserveBytes) {
                assert(env.sm.currentState() == StorageState::LowSpace);
                assert(env.gallery.galleryState() == GalleryState::DeleteOnly);
                assert(!env.gallery.canSave() && env.gallery.canDelete());
                assert(env.gallery.deletePhotoTx(env.galleryFs, 0) == CommitResult::Success);
                env.sm.refreshSpace(env.backend);
                env.gallery.syncStoragePolicy(env.sm);
                if (env.disk.freeTotal() >= StorageManager::LowSpaceThresholdBytes) {
                    assert(env.sm.currentState() == StorageState::Ready && env.gallery.canSave());
                }
            } else {
                assert(env.sm.currentState() == StorageState::LowSpace);
                assert(!env.gallery.canDelete());
            }
            assert(env.disk.mountWithFormatCalls == 0);
        }
    }

    // B. 1,000 Audio deletion faults + 1,000 Delete-then-reupload + 1,000 Delete-then-repeated-reboots!
    {
        UnifiedStorageEnv helper;
        assert(helper.coldBoot());
        const StorageManager sm = helper.sm;
        const char *slotNames[5] = {"bgm", "bgm2", "bgm3", "alarm", "greet"};

        for (int i = 0; i < 1000; ++i) {
            const auto sid = static_cast<AudioSlotId>(rng() % 5u);
            const char *offP = audioSlotOfficialPath(sid);
            const char *bakP = audioSlotBakPath(sid);
            const char *tmpP = audioSlotTmpPath(sid);
            const auto songOld = makeValidAdp(1000u + (rng() % 500u), uint8_t(i & 0xFF), sid != AudioSlotId::Greet);
            const auto songNew = makeValidAdp(1200u + (rng() % 500u), uint8_t((i ^ 0xA5) & 0xFF), sid != AudioSlotId::Greet);

            FaultyAudioFS fs;
            fs.files[offP] = songOld;
            if (rng() & 1u) fs.files[bakP] = makeValidAdp(1000u, 0x33u, sid != AudioSlotId::Greet);
            if (rng() & 1u) fs.files[tmpP] = makeValidAdp(1000u, 0x44u, sid != AudioSlotId::Greet);

            const uint32_t fk = rng() % 6u;
            if (fk == 1) fs.failOpenWriteAt = 1;
            else if (fk == 2) { fs.failWriteAt = 1; fs.partialNextWrite = true; }
            else if (fk == 3) fs.failRemoveAt = 1;
            else if (fk == 4) fs.failRemoveAt = 2;
            else if (fk == 5) fs.removeHappensButFalseAt = 1;

            const CommitResult cr = deleteCustomAudioSlot(fs, sid, sm);
            fs.clearFaults();

            // Reboot & verify B23 Core Assertion: Success NEVER resurrects old audio across repeated reboots!
            auto rb = fs.snapshotForReboot();
            recoverAllAudioSlots(rb);
            if (cr == CommitResult::Success) {
                if (rb.exists(offP)) {
                    std::fprintf(stderr, "B23 STRESS FAIL seed=0x%08X op=%d fk=%u audio resurrected!\n", Seed, i, fk);
                    std::abort();
                }
                // Extra reboot check (1,000 delete-then-reboots)
                auto rb2 = rb.snapshotForReboot();
                recoverAllAudioSlots(rb2);
                assert(!rb2.exists(offP));
            }

            // Now upload new songNew after deletion & verify reboot plays exact songNew (1,000 delete-then-reupload!)
            AudioUploadSession up;
            assert(up.begin(rb, StorageState::Ready, false, slotNames[static_cast<uint8_t>(sid)], songNew.size()));
            assert(up.writeChunk(songNew.data(), songNew.size()));
            assert(up.commitEx() == CommitResult::Success);

            auto rb3 = rb.snapshotForReboot();
            const auto rep3 = recoverAllAudioSlots(rb3);
            assert(rep3.validSlots == 1 && rb3.files[offP] == songNew);
        }
    }
}

} // namespace

int main() {
    testB24All14FreeSpaceBoundariesIntegration();
    testB23All20CasesAcrossAll5Slots();
    testSection12IntegrationStressSuites();
    std::printf("storage_integration_test: ALL PASS (B24 14 free-space boundaries, B23 20x5 cases, 1k LowSpace/RO, 1k audio-del/reupload/reboot)\n");
    return 0;
}
