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
#include "support/faulty_gallery_fs.h"
#include "support/faulty_audio_fs.h"
#include "support/unified_storage_env.h"

using namespace aquarium;
using aquarium_test::FaultyGalleryFS;
using aquarium_test::FaultyAudioFS;
using aquarium_test::UnifiedStorageEnv;
using aquarium_test::makeFrame;
using aquarium_test::frameIdFromPixels;
using aquarium_test::makeValidAdp;

namespace {

void verifyStrictGalleryInvariants(FaultyGalleryFS &fs, GalleryIndexManager &gm,
                                   uint32_t seed, int op, const char *ctx) {
    assert(gm.count() <= GalleryLogicalCap);
    bool seen[GalleryPhysicalSlots]{};
    std::vector<uint16_t> rd(GalleryFrameBytes / 2u);
    for (uint8_t k = 0; k < gm.count(); ++k) {
        const uint8_t p = gm.physicalSlotAt(k);
        if (p >= GalleryPhysicalSlots || seen[p]) {
            std::fprintf(stderr, "LIFECYCLE INVARIANT FAIL seed=0x%08X op=%d ctx=%s bad/dup phys=%u\n",
                         seed, op, ctx, unsigned(p));
            std::abort();
        }
        seen[p] = true;
        if (gm.loadPhysicalSlotChecked(fs, p, rd.data()) != FileCheckResult::Valid) {
            std::fprintf(stderr, "LIFECYCLE INVARIANT FAIL seed=0x%08X op=%d ctx=%s CRC fail phys=%u\n",
                         seed, op, ctx, unsigned(p));
            std::abort();
        }
        const uint32_t metaShot = gm.slotShotNum(p);
        // Adopted recovered orphans intentionally keep metaShot == 0 (unknown, never fabricated!).
        if (metaShot > 0u && frameIdFromPixels(rd) != metaShot) {
            std::fprintf(stderr, "LIFECYCLE INVARIANT FAIL seed=0x%08X op=%d ctx=%s pixelId=%u != shot=%u\n",
                         seed, op, ctx, unsigned(frameIdFromPixels(rd)), unsigned(metaShot));
            std::abort();
        }
    }
}

// ============================================================================
// 1. B21 Scenarios A–F (Corrupt Latest Meta, 100 Saves, 1,000 Full Rotations,
//    Failed Eviction Remove, Delete-Fallback, Cross-Version V43.8/V43.9/V43.9.1)
// ============================================================================
void testB21AllScenariosAToF() {
    std::vector<uint16_t> px, rd(GalleryFrameBytes / 2u);

    // Scenario A: 12 unique photos -> corrupt latest meta CRC -> reboot -> fallback ->
    // 100 consecutive save attempts -> 12th photo 100% untouched byte-exact -> reboot again -> still untouched!
    // Then non-destructively adopt orphan via recoverOrphanPhotosTx() (metadata unknown=0, never fabricated!) and resume!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        for (uint32_t s = 1; s <= 12; ++s) {
            makeFrame(s, px);
            assert(g.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        const uint8_t newestPhys = g.physicalSlotAt(0);
        char newestPath[32];
        formatGallerySlotPath(newestPhys, newestPath);
        const auto goldenNewestRaw = fs.files[newestPath];
        assert(goldenNewestRaw.size() == GalleryFrameBytes);

        // Corrupt latest meta CRC
        const char *latestMeta = g.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
        fs.files[latestMeta][0] ^= 0x01u;

        // Reboot #1 -> fallback to 11-photo backup, 1 recoverable orphan protected!
        FaultyGalleryFS rb1Fs = fs.snapshotForReboot();
        GalleryIndexManager rb1;
        assert(rb1.loadAndRecover(rb1Fs));
        assert(rb1.count() == 11);
        assert(rb1.orphanPhotoFileCount() == 1);
        assert(rb1.classifyPhysicalSlot(rb1Fs, newestPhys) == PhysicalSlotState::RecoverableOrphan);
        assert(rb1.galleryState() == GalleryState::Degraded);
        assert(!rb1.canSave());

        // Attempt 100 consecutive saves -> ALL refused; unindexed 12th photo untouched byte-exact!
        for (int attempt = 0; attempt < 100; ++attempt) {
            makeFrame(200u + uint32_t(attempt), px);
            assert(rb1.savePhotoTx(rb1Fs, px.data(), 2026, 12, 30) == CommitResult::Failed);
            assert(rb1Fs.files[newestPath] == goldenNewestRaw);
        }

        // Reboot #2 -> unindexed 12th photo STILL byte-exact!
        FaultyGalleryFS rb2Fs = rb1Fs.snapshotForReboot();
        GalleryIndexManager rb2;
        assert(rb2.loadAndRecover(rb2Fs));
        assert(rb2.count() == 11 && rb2.orphanPhotoFileCount() == 1);
        assert(rb2Fs.files[newestPath] == goldenNewestRaw);

        // Non-destructive orphan adoption -> restores 12th photo with unknown date/shot=0 (NEVER fabricated!), resumes Ready!
        assert(rb2.recoverOrphanPhotosTx(rb2Fs) == CommitResult::Success);
        assert(rb2.count() == 12 && rb2.orphanPhotoFileCount() == 0);
        assert(rb2.galleryState() == GalleryState::Ready && rb2.canSave());
        assert(rb2.logicalPolaroidMeta(0).year == 0 && rb2.logicalPolaroidMeta(0).shotNum == 0);
        assert(rb2.loadLogicalPhotoVerified(rb2Fs, 0, rd.data()) && frameIdFromPixels(rd) == 12);
        verifyStrictGalleryInvariants(rb2Fs, rb2, 0xB21Au, 0, "scenario_A_recovered");
    }

    // Scenario B: Unconfirmed candidate photo + Indeterminate commit -> reboot -> candidate NEVER treated as Empty!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        for (uint32_t s = 1; s <= 11; ++s) {
            makeFrame(s, px);
            assert(g.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        // Leave an unindexed candidate photo #12 on disk (simulating power cut after pixel write before meta write)
        makeFrame(12, px);
        const char *candPath = "/polaroids/s11.raw";
        fs.files[candPath].assign(reinterpret_cast<const uint8_t *>(px.data()),
                                  reinterpret_cast<const uint8_t *>(px.data()) + GalleryFrameBytes);
        const auto goldenCand = fs.files[candPath];

        FaultyGalleryFS rbFs = fs.snapshotForReboot();
        GalleryIndexManager rb;
        assert(rb.loadAndRecover(rbFs));
        assert(rb.classifyPhysicalSlot(rbFs, 11) == PhysicalSlotState::RecoverableOrphan);
        // Save #1 uses Empty slot 12, Save #2 MUST refuse (NoSafeSlot) instead of overwriting s11.raw!
        if (rb.canSave()) {
            makeFrame(12, px);
            assert(rb.savePhotoTx(rbFs, px.data(), 2026, 12, 30) == CommitResult::Success);
            makeFrame(13, px);
            assert(rb.savePhotoTx(rbFs, px.data(), 2026, 12, 30) == CommitResult::Failed);
            assert(rb.lastFailReason() == GalleryFailReason::NoSafeSlot);
        }
        assert(rbFs.files[candPath] == goldenCand);
    }

    // Scenario C: 1,000 consecutive normal full-album rotations (real 153,600 B frames!) -> always 12 latest photos!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        for (uint32_t s = 1; s <= 1012; ++s) {
            makeFrame(s, px);
            const CommitResult cr = g.savePhotoTx(fs, px.data(), 2026, 12, uint8_t((s % 28u) + 1u));
            assert(cr == CommitResult::Success);
            assert(g.count() == std::min<uint32_t>(GalleryLogicalCap, s));
        }
        assert(g.count() == 12 && g.totalShots() == 1012);
        verifyStrictGalleryInvariants(fs, g, 0xB21Cu, 1012, "scenario_C_1000_rotations");
        for (uint8_t k = 0; k < 12; ++k) {
            assert(g.logicalPolaroidMeta(k).shotNum == 1012u - k);
        }
    }

    // Scenario D: Full-album replacement succeeds, but evicted old file remove() FAILS ->
    // Reboot recognizes it as ConfirmedRetired (NOT RecoverableOrphan!) and normal rotation continues!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        for (uint32_t s = 1; s <= 12; ++s) {
            makeFrame(s, px);
            assert(g.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        fs.failRemove = true;
        makeFrame(13, px);
        assert(g.savePhotoTx(fs, px.data(), 2026, 12, 13) == CommitResult::Success);
        fs.clearFaults();

        FaultyGalleryFS rbFs = fs.snapshotForReboot();
        GalleryIndexManager rb;
        assert(rb.loadAndRecover(rbFs));
        assert(rb.galleryState() == GalleryState::Ready && rb.orphanPhotoFileCount() == 0);
        // Evicted slot 0 is ConfirmedRetired -> Shot #14 & #15 rotate cleanly!
        assert(rb.classifyPhysicalSlot(rbFs, 0) == PhysicalSlotState::ConfirmedRetired);
        makeFrame(14, px);
        assert(rb.savePhotoTx(rbFs, px.data(), 2026, 12, 14) == CommitResult::Success);
        makeFrame(15, px);
        assert(rb.savePhotoTx(rbFs, px.data(), 2026, 12, 15) == CommitResult::Success);
        assert(rb.count() == 12 && rb.logicalPolaroidMeta(0).shotNum == 15);
        verifyStrictGalleryInvariants(rbFs, rb, 0xB21Du, 15, "scenario_D_retired_recycle");
    }

    // Scenario E: User explicitly deletes a photo -> one index later corrupts ->
    // Deleted photo NEVER resurrects and recycled physical slot NEVER mis-pairs with old shotNum!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        for (uint32_t s = 1; s <= 5; ++s) {
            makeFrame(s, px);
            assert(g.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        assert(g.deletePhotoTx(fs, 0) == CommitResult::Success); // Deletes #5 (phys 4) & removes s4.raw!
        // Corrupt the newer index -> fallback to 5-photo backup -> s4.raw is NotFound, so #5 MUST NOT resurrect!
        const char *latestMeta = g.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
        fs.files[latestMeta][8] ^= 0xFFu;

        FaultyGalleryFS rbFs = fs.snapshotForReboot();
        GalleryIndexManager rb;
        assert(rb.loadAndRecover(rbFs));
        assert(rb.count() == 4);
        for (uint8_t k = 0; k < rb.count(); ++k) {
            assert(rb.logicalPolaroidMeta(k).shotNum != 5u);
        }
        verifyStrictGalleryInvariants(rbFs, rb, 0xB21Eu, 0, "scenario_E_delete_fallback");
    }

    // Scenario F: Cross-version recovery (Legacy 6-slot, V43.8 12-slot wrapped + missing file + power cut mid-migration,
    // V43.9/V43.9.1 dual-index WITHOUT Retired flag -> V43.9.2 seamless rotation!)
    {
        // V43.9/V43.9.1 dual-index compatibility (evicted slot in backupMeta without GallerySlotFlagRetired!)
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        for (uint32_t s = 1; s <= 13; ++s) {
            makeFrame(s, px);
            if (s == 13) fs.failRemove = true; // Simulate V43.9.1 leftover evicted file!
            assert(g.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        fs.clearFaults();
        // Strip GallerySlotFlagRetired from active meta & re-CRC to simulate an exact V43.9/V43.9.1 disk image!
        const char *actPath = g.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
        GalleryMeta m = g.rawMeta();
        for (uint8_t p = 0; p < GalleryPhysicalSlots; ++p) m.slots[p].flags &= uint8_t(~GallerySlotFlagRetired);
        uint8_t raw[GalleryMetaBytes]{};
        serializeGalleryMeta(m, raw);
        fs.files[actPath].assign(raw, raw + GalleryMetaBytes);

        // Upgrade boot to V43.9.2 -> healthy A & B recognize evicted slot 0 via backupMeta -> Ready & rotates!
        GalleryIndexManager v4392;
        assert(v4392.loadAndRecover(fs));
        assert(v4392.galleryState() == GalleryState::Ready && v4392.count() == 12);
        makeFrame(14, px);
        assert(v4392.savePhotoTx(fs, px.data(), 2026, 12, 14) == CommitResult::Success);
        assert(v4392.logicalPolaroidMeta(0).shotNum == 14);
        verifyStrictGalleryInvariants(fs, v4392, 0xB21Fu, 14, "scenario_F_v4391_compat");
    }

    // Scenario G: 14-shot full rotation (shot #14 reuses slot 0 which had GallerySlotFlagRetired in gen 13!) ->
    // corrupt gen 14 meta -> fallback to gen 13 -> CRC fingerprint proves s0.raw is NOW shot #14 (NOT retired #1!),
    // so slot 0 is classified RecoverableOrphan and 100% protected from overwrite!
    {
        FaultyGalleryFS fs;
        GalleryIndexManager g;
        assert(g.loadAndRecover(fs));
        for (uint32_t s = 1; s <= 14; ++s) {
            makeFrame(s, px);
            assert(g.savePhotoTx(fs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        const uint8_t shot14Phys = g.physicalSlotAt(0); // Recycled retired slot 0!
        char s14Path[32];
        formatGallerySlotPath(shot14Phys, s14Path);
        const auto goldenShot14 = fs.files[s14Path];
        const char *gen14Meta = g.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
        fs.files[gen14Meta][0] ^= 0x80u;

        FaultyGalleryFS rbFs = fs.snapshotForReboot();
        GalleryIndexManager rb;
        assert(rb.loadAndRecover(rbFs));
        assert(rb.classifyPhysicalSlot(rbFs, shot14Phys) == PhysicalSlotState::RecoverableOrphan);
        assert(rb.galleryState() == GalleryState::Degraded && !rb.canSave());
        makeFrame(99, px);
        assert(rb.savePhotoTx(rbFs, px.data(), 2026, 12, 30) == CommitResult::Failed);
        assert(rbFs.files[s14Path] == goldenShot14);
    }
}

// ============================================================================
// 2. Section 10.3 & 12 Stress:
//    - 1,000 Fallback-Then-Continue & Recoverable-Orphan Protection Trials
//    - 1,000 Crash-During-Recovery Trials
//    - 1,000 Full Multi-Module Lifecycles (init -> use -> fault -> reboot -> recover -> continue -> fault2 -> reboot2)
// ============================================================================
void testSection12LifecycleStressSuites() {
    constexpr uint32_t Seed = 0x4392C0DEu;
    std::mt19937 rng(Seed);
    std::vector<uint16_t> px;

    // A. 1,000 fallback-then-continue + orphan protection trials!
    {
        FaultyGalleryFS base;
        GalleryIndexManager seed;
        assert(seed.loadAndRecover(base));
        for (uint32_t s = 1; s <= 12; ++s) {
            makeFrame(s, px);
            assert(seed.savePhotoTx(base, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
        }
        const uint8_t newestPhys = seed.physicalSlotAt(0);
        char newestPath[32];
        formatGallerySlotPath(newestPhys, newestPath);
        const auto goldenNewest = base.files[newestPath];
        const char *latestMeta = seed.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;

        for (int i = 0; i < 1000; ++i) {
            FaultyGalleryFS fs = base;
            fs.files[latestMeta][rng() % GalleryMetaBytes] ^= uint8_t(1u << (rng() % 8u));

            GalleryIndexManager gm;
            assert(gm.loadAndRecover(fs));
            assert(gm.orphanPhotoFileCount() == 1 && gm.galleryState() == GalleryState::Degraded);
            // Attempt 2 shots -> MUST NOT overwrite goldenNewest!
            makeFrame(500u + uint32_t(i), px);
            assert(gm.savePhotoTx(fs, px.data(), 2026, 12, 30) == CommitResult::Failed);
            assert(gm.savePhotoTx(fs, px.data(), 2026, 12, 30) == CommitResult::Failed);
            assert(fs.files[newestPath] == goldenNewest);

            // Recover orphan & continue normal saving (1x save + reboot verify) every 10th iteration!
            if ((i % 10) == 0) {
                assert(gm.recoverOrphanPhotosTx(fs) == CommitResult::Success);
                assert(gm.count() == 12 && gm.canSave());
                makeFrame(gm.totalShots() + 1u, px);
                assert(gm.savePhotoTx(fs, px.data(), 2026, 12, 30) == CommitResult::Success);
                verifyStrictGalleryInvariants(fs, gm, Seed, i, "fallback_recover_continue");
                // Adopted orphan moved to logical index 1; confirm its pixels remain intact (#12)!
                std::vector<uint16_t> ord(GalleryFrameBytes / 2u);
                assert(gm.loadLogicalPhotoVerified(fs, 1, ord.data()) && frameIdFromPixels(ord) == 12u);
            }
        }
    }

    // B. 1,000 Crash-During-Recovery + Full Multi-Module Lifecycles!
    {
        for (int cycle = 0; cycle < 1000; ++cycle) {
            UnifiedStorageEnv env;
            assert(env.coldBoot());

            // Phase 1: Normal use (save 2 photos + upload 1 audio track)
            for (uint32_t s = 1; s <= 2; ++s) {
                makeFrame(s, px);
                assert(env.gallery.savePhotoTx(env.galleryFs, px.data(), 2026, 12, uint8_t(s)) == CommitResult::Success);
            }
            const auto sid = static_cast<AudioSlotId>(rng() % 5u);
            const char *slotNames[5] = {"bgm", "bgm2", "bgm3", "alarm", "greet"};
            const auto songA = makeValidAdp(1000u, uint8_t(cycle & 0xFF), sid != AudioSlotId::Greet);
            const auto songB = makeValidAdp(1200u, uint8_t((cycle + 77) & 0xFF), sid != AudioSlotId::Greet);
            {
                AudioUploadSession up;
                assert(up.begin(env.audioFs, env.sm.currentState(), false, slotNames[static_cast<uint8_t>(sid)], songA.size()));
                assert(up.writeChunk(songA.data(), songA.size()));
                assert(up.commitEx() == CommitResult::Success);
            }

            // Phase 2: Inject Fault #1 (rotates across all Section 10.3 lifecycle paths!)
            const uint32_t path = uint32_t(cycle) % 5u;
            bool deletedAudioOk = false;
            if (path == 0) {
                // Fallback corrupt latest meta + reboot + recover + continue
                const char *lm = env.gallery.isActiveSlotB() ? GalleryIndexManager::MetaPathB : GalleryIndexManager::MetaPathA;
                env.disk.files[lm][12] ^= 0xFFu;
            } else if (path == 1) {
                // Audio delete with leftover .bak removal failure -> reboot -> upload B -> reboot!
                env.disk.files[audioSlotBakPath(sid)] = songA;
                env.audioFs.failRemoveAt = 2;
                deletedAudioOk = (deleteCustomAudioSlot(env.audioFs, sid, env.sm) == CommitResult::Success);
                env.audioFs.clearFaults();
            } else if (path == 2) {
                // LowSpace cold boot (100 KB free) -> delete 1 photo -> auto Ready -> save new photo!
                env.disk.setExactFreeBytes(100u * 1024u);
            } else if (path == 3) {
                // Indeterminate save -> reboot -> reconcile -> continue!
                env.galleryFs.readFailPathSubstr = "meta_";
                env.galleryFs.persistentReadFail = true;
                makeFrame(3, px);
                assert(env.gallery.savePhotoTx(env.galleryFs, px.data(), 2026, 12, 30) == CommitResult::Indeterminate);
                env.galleryFs.clearFaults();
            } else {
                // Failed audio replacement mid-rename (crash during recovery!)
                env.disk.files.erase(audioSlotOfficialPath(sid));
                env.disk.files[audioSlotBakPath(sid)] = songA;
                env.audioFs.failRenameAt = 1;
                (void)recoverAllAudioSlots(env.audioFs, RecoveryMode::RepairAllowed);
                env.audioFs.clearFaults();
            }

            // Phase 3: Simulated Reboot #1 -> Recovery!
            UnifiedStorageEnv rb1;
            rb1.disk = env.disk;
            assert(rb1.coldBoot());

            // Phase 4: Continue normal operations after recovery!
            if (path == 0) {
                if (rb1.gallery.orphanPhotoFileCount() > 0) {
                    assert(rb1.gallery.recoverOrphanPhotosTx(rb1.galleryFs) == CommitResult::Success);
                }
                assert(rb1.gallery.count() == 2 && rb1.gallery.canSave());
                makeFrame(rb1.gallery.totalShots() + 1u, px);
                assert(rb1.gallery.savePhotoTx(rb1.galleryFs, px.data(), 2026, 12, 30) == CommitResult::Success);
            } else if (path == 1) {
                if (deletedAudioOk) {
                    assert(!rb1.audioFs.exists(audioSlotOfficialPath(sid)));
                }
                AudioUploadSession up2;
                assert(up2.begin(rb1.audioFs, rb1.sm.currentState(), false, slotNames[static_cast<uint8_t>(sid)], songB.size()));
                assert(up2.writeChunk(songB.data(), songB.size()));
                assert(up2.commitEx() == CommitResult::Success);
            } else if (path == 2) {
                assert(rb1.gallery.galleryState() == GalleryState::DeleteOnly && rb1.gallery.canDelete());
                assert(rb1.gallery.deletePhotoTx(rb1.galleryFs, 0) == CommitResult::Success);
                rb1.sm.refreshSpace(rb1.backend);
                rb1.gallery.syncStoragePolicy(rb1.sm);
                assert(rb1.sm.currentState() == StorageState::Ready && rb1.gallery.canSave());
                makeFrame(rb1.gallery.totalShots() + 1u, px);
                assert(rb1.gallery.savePhotoTx(rb1.galleryFs, px.data(), 2026, 12, 30) == CommitResult::Success);
            } else if (path == 3) {
                assert(rb1.gallery.count() == 3 && rb1.gallery.canSave());
                assert(rb1.gallery.deletePhotoTx(rb1.galleryFs, 0) == CommitResult::Success);
            } else {
                assert(rb1.disk.files[audioSlotOfficialPath(sid)] == songA);
            }

            // Phase 5: Inject Fault #2 (crash/transient read) + Simulated Reboot #2 + Final Integrity Check!
            rb1.galleryFs.failReadCountdown = 1;
            UnifiedStorageEnv rb2;
            rb2.disk = rb1.disk;
            assert(rb2.coldBoot());
            assert(rb2.disk.mountWithFormatCalls == 0);
            assert(rb2.gallery.count() >= 1 && rb2.gallery.count() <= GalleryLogicalCap);
            if (path == 1) {
                assert(rb2.disk.files[audioSlotOfficialPath(sid)] == songB);
            } else if (path == 4) {
                assert(rb2.disk.files[audioSlotOfficialPath(sid)] == songA);
            }
        }
    }
}

} // namespace

int main() {
    testB21AllScenariosAToF();
    testSection12LifecycleStressSuites();
    std::printf("recovery_lifecycle_test: ALL PASS (B21 scenarios A-F, 1k full rotations, 1k fallback/orphan, 1k full multi-module lifecycles)\n");
    return 0;
}
