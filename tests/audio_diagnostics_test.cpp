#include <cassert>
#include <cstdio>
#include <random>
#include <string>
#include "../src/storage_manager.h"
#include "../src/audio_upload_session.h"
#include "../src/audio_diagnostics.h"
#include "../src/diagnostics.h"
#include "support/faulty_audio_fs.h"

using namespace aquarium;
using aquarium_test::FaultyAudioFS;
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

// ============================================================================
// 1. B30 All 12 Real-Time Audio Diagnostics Scenarios (Section 10.6)
// ============================================================================
void testB30All12AudioDiagnosticsScenarios() {
    StorageManager sm;
    MockStorageBackend be;
    assert(sm.begin(be));

    FaultyAudioFS fs;
    AudioDiagnosticsTracker diag;
    diag.refreshAll(fs);
    for (uint8_t i = 0u; i < 5u; ++i) {
        assert(diag.slotState(static_cast<AudioSlotId>(i)) == AudioSlotState::Empty);
    }
    assert(diag.playableMask() == 0u && diag.pendingRecoveryMask() == 0u &&
           diag.pendingCleanupMask() == 0u && diag.corruptMask() == 0u && !diag.hasAnyIoError());

    const auto songA = makeValidAdp(2000u, 0x11u, true);
    const auto songB = makeValidAdp(2400u, 0x22u, true);
    const auto greet = makeValidAdp(1000u, 0x33u, false);

    // Scenario 1: Upload valid audio -> live refresh immediately reports Ready & playable!
    {
        AudioUploadSession up;
        assert(up.begin(fs, sm.currentState(), false, "bgm", songA.size()));
        diag.refreshSlot(fs, AudioSlotId::Bgm1, true);
        assert(diag.slotState(AudioSlotId::Bgm1) == AudioSlotState::Uploading);
        assert(up.writeChunk(songA.data(), songA.size()));
        assert(up.commitEx() == CommitResult::Success);
        diag.refreshSlot(fs, AudioSlotId::Bgm1, false);
        assert(diag.slotState(AudioSlotId::Bgm1) == AudioSlotState::Ready);
        assert((diag.playableMask() & 1u) != 0u);
        assert(diag.pendingRecoveryMask() == 0u && diag.pendingCleanupMask() == 0u);
    }

    // Scenario 2: Delete valid audio cleanly -> immediately Empty (no reboot needed!)
    {
        assert(deleteCustomAudioSlot(fs, AudioSlotId::Bgm1, sm) == CommitResult::Success);
        diag.refreshSlot(fs, AudioSlotId::Bgm1, false);
        assert(diag.slotState(AudioSlotId::Bgm1) == AudioSlotState::Empty);
        assert((diag.playableMask() & 1u) == 0u && diag.pendingCleanupMask() == 0u);
    }

    // Scenario 3 & 4: Delete with leftover .bak remove failure -> IMMEDIATELY CleanupPending ->
    //                 subsequent cleanup/recovery clears CleanupPending back to Empty!
    {
        fs.files[audioSlotOfficialPath(AudioSlotId::Bgm2)] = songA;
        fs.files[audioSlotBakPath(AudioSlotId::Bgm2)] = songB;
        fs.failRemoveAt = 2; // .adp removed, .bak remove fails -> .del stays!
        assert(deleteCustomAudioSlot(fs, AudioSlotId::Bgm2, sm) == CommitResult::Success);
        fs.clearFaults();
        diag.refreshSlot(fs, AudioSlotId::Bgm2, false);
        assert(diag.slotState(AudioSlotId::Bgm2) == AudioSlotState::CleanupPending);
        assert((diag.pendingCleanupMask() & (1u << 1)) != 0u);
        assert((diag.playableMask() & (1u << 1)) == 0u);

        // Subsequent recovery cleans leftover .bak & .del -> CleanupPending immediately cleared!
        const auto rep = recoverAllAudioSlots(fs, RecoveryMode::RepairAllowed);
        diag.noteRecoveryComplete(fs, rep);
        assert(diag.slotState(AudioSlotId::Bgm2) == AudioSlotState::Empty);
        assert(diag.pendingCleanupMask() == 0u && diag.totalRecoveryRuns() == 1u);
    }

    // Scenario 5: Upload aborted mid-stream -> original audio STILL Ready & playable!
    {
        fs.files[audioSlotOfficialPath(AudioSlotId::Bgm1)] = songA;
        diag.refreshSlot(fs, AudioSlotId::Bgm1, false);
        assert(diag.slotState(AudioSlotId::Bgm1) == AudioSlotState::Ready);

        AudioUploadSession up;
        assert(up.begin(fs, sm.currentState(), false, "bgm", songB.size()));
        diag.refreshSlot(fs, AudioSlotId::Bgm1, true);
        assert(diag.slotState(AudioSlotId::Bgm1) == AudioSlotState::Uploading);
        assert(up.writeChunk(songB.data(), 64u));
        up.abort(AudioUploadError::Aborted);
        diag.noteUploadFailure();
        diag.refreshSlot(fs, AudioSlotId::Bgm1, false);
        assert(diag.slotState(AudioSlotId::Bgm1) == AudioSlotState::Ready);
        assert((diag.playableMask() & 1u) != 0u);
        assert(diag.totalUploadFailures() == 1u);
    }

    // Scenario 6: Committed .del + official .adp still present -> DeletePending!
    {
        AudioDeleteRecord drec{};
        drec.slot = static_cast<uint8_t>(AudioSlotId::Bgm3);
        drec.state = static_cast<uint8_t>(AudioDeleteState::Committed);
        uint8_t raw[AudioDeleteRecordBytes]{};
        serializeAudioDeleteRecord(drec, raw);
        fs.files[audioSlotDelPath(AudioSlotId::Bgm3)].assign(raw, raw + sizeof(raw));
        fs.files[audioSlotOfficialPath(AudioSlotId::Bgm3)] = songA;
        diag.refreshSlot(fs, AudioSlotId::Bgm3, false);
        assert(diag.slotState(AudioSlotId::Bgm3) == AudioSlotState::DeletePending);
        assert((diag.playableMask() & (1u << 2)) == 0u);
        assert((diag.pendingCleanupMask() & (1u << 2)) != 0u);
    }

    // Scenario 7: Corrupt .del record -> Corrupt & pendingRecovery!
    {
        fs.files[audioSlotDelPath(AudioSlotId::Alarm)].assign(AudioDeleteRecordBytes, 0xEEu);
        diag.refreshSlot(fs, AudioSlotId::Alarm, false);
        assert(diag.slotState(AudioSlotId::Alarm) == AudioSlotState::Corrupt);
        assert((diag.corruptMask() & (1u << 3)) != 0u);
        assert((diag.pendingRecoveryMask() & (1u << 3)) != 0u);
    }

    // Scenario 8 & 9: Transient probe error -> Unknown (hadIoError=true) -> retry succeeds -> clears anomaly!
    {
        fs.files[audioSlotOfficialPath(AudioSlotId::Greet)] = greet;
        fs.readFailPathSubstr = "custom_greet";
        fs.persistentReadFail = true;
        diag.refreshSlot(fs, AudioSlotId::Greet, false);
        assert(diag.slotState(AudioSlotId::Greet) == AudioSlotState::Unknown);
        assert(diag.hasAnyIoError());

        fs.clearFaults();
        diag.refreshSlot(fs, AudioSlotId::Greet, false);
        assert(diag.slotState(AudioSlotId::Greet) == AudioSlotState::Ready);
        assert(!diag.hasAnyIoError());
    }

    // Scenario 10 & 11: Multi-slot heterogeneous states simultaneously (zero cross-slot pollution!)
    //   Bgm1=Ready, Bgm2=RecoveryPending (.bak only), Bgm3=DeletePending, Alarm=Corrupt, Greet=Ready!
    {
        fs.files[audioSlotBakPath(AudioSlotId::Bgm2)] = songB;
        diag.refreshSlot(fs, AudioSlotId::Bgm2, false);
        assert(diag.slotState(AudioSlotId::Bgm1) == AudioSlotState::Ready);
        assert(diag.slotState(AudioSlotId::Bgm2) == AudioSlotState::RecoveryPending);
        assert(diag.slotState(AudioSlotId::Bgm3) == AudioSlotState::DeletePending);
        assert(diag.slotState(AudioSlotId::Alarm) == AudioSlotState::Corrupt);
        assert(diag.slotState(AudioSlotId::Greet) == AudioSlotState::Ready);

        // Delete Bgm1 and immediately re-upload songB -> ONLY Bgm1 changes; other 4 slots untouched!
        assert(deleteCustomAudioSlot(fs, AudioSlotId::Bgm1, sm) == CommitResult::Success);
        diag.refreshSlot(fs, AudioSlotId::Bgm1, false);
        assert(diag.slotState(AudioSlotId::Bgm1) == AudioSlotState::Empty);
        AudioUploadSession up;
        assert(up.begin(fs, sm.currentState(), false, "bgm", songB.size()));
        assert(up.writeChunk(songB.data(), songB.size()));
        assert(up.commitEx() == CommitResult::Success);
        diag.refreshSlot(fs, AudioSlotId::Bgm1, false);
        assert(diag.slotState(AudioSlotId::Bgm1) == AudioSlotState::Ready);
        assert(diag.slotState(AudioSlotId::Bgm2) == AudioSlotState::RecoveryPending);
        assert(diag.slotState(AudioSlotId::Bgm3) == AudioSlotState::DeletePending);
        assert(diag.slotState(AudioSlotId::Alarm) == AudioSlotState::Corrupt);
        assert(diag.slotState(AudioSlotId::Greet) == AudioSlotState::Ready);
    }

    // Scenario 12: 100 consecutive health / diagnostics inspections cause STRICTLY ZERO file mutations!
    {
        fs.mutations.reset();
        const auto filesBefore = fs.files;
        for (int i = 0; i < 100; ++i) {
            diag.refreshAll(fs);
            DeviceHealthSnapshot h{};
            h.audioPendingMask = diag.pendingRecoveryMask();
            h.audioPendingCleanupMask = diag.pendingCleanupMask();
            h.audioCorruptMask = diag.corruptMask();
            h.audioHadIoErr = diag.hasAnyIoError();
            for (uint8_t s = 0u; s < 5u; ++s) {
                h.audioSlotStates[s] = diag.slotState(static_cast<AudioSlotId>(s));
            }
            h.audioUploadFails = diag.totalUploadFailures();
            h.audioDeleteFails = diag.totalDeleteFailures();
            h.audioRecoveryRuns = diag.totalRecoveryRuns();
            char buf[1792]{};
            const size_t n = formatDeviceHealthJson(h, buf, sizeof(buf));
            assert(n > 150u && n < sizeof(buf));
            if (i == 0) {
                const std::string js(buf);
                assert(js.find("\"slots\":[\"READY\",\"RECOVERY_PENDING\",\"DELETE_PENDING\",\"CORRUPT\",\"READY\"]") != std::string::npos);
                assert(js.find("\"up_fails\":1") != std::string::npos);
                assert(js.find("\"rec_runs\":1") != std::string::npos);
            }
        }
        assert(fs.mutations.total() == 0);
        assert(fs.files == filesBefore);
    }
}

// ============================================================================
// 2. Section 12.4 Stress: 1,000 Live Audio Diagnostics Refreshes Across All 5 Slots!
// ============================================================================
void testB30Stress1000LiveDiagnosticsRefreshes() {
    StorageManager sm;
    MockStorageBackend be;
    assert(sm.begin(be));
    FaultyAudioFS fs;
    AudioDiagnosticsTracker diag;
    std::mt19937 rng(0x4393B300u);
    const char *names[5] = {"bgm", "bgm2", "bgm3", "alarm", "greet"};
    const auto loopAdp = makeValidAdp(1200u, 0x5Au, true);
    const auto greetAdp = makeValidAdp(800u, 0xA5u, false);

    for (int step = 0; step < 1000; ++step) {
        const uint8_t idx = uint8_t(rng() % 5u);
        const auto sid = static_cast<AudioSlotId>(idx);
        const auto &adp = (sid == AudioSlotId::Greet) ? greetAdp : loopAdp;
        const uint32_t op = rng() % 4u;

        if (op == 0u) {
            // Upload valid track
            AudioUploadSession up;
            if (up.begin(fs, sm.currentState(), false, names[idx], adp.size()) &&
                up.writeChunk(adp.data(), adp.size()) &&
                up.commitEx() == CommitResult::Success) {
                diag.refreshSlot(fs, sid, false);
                assert(diag.slotState(sid) == AudioSlotState::Ready);
                assert((diag.playableMask() & (1u << idx)) != 0u);
            } else {
                diag.noteUploadFailure();
                diag.refreshSlot(fs, sid, false);
            }
        } else if (op == 1u) {
            // Clean delete
            assert(deleteCustomAudioSlot(fs, sid, sm) == CommitResult::Success);
            diag.refreshSlot(fs, sid, false);
            assert(diag.slotState(sid) == AudioSlotState::Empty);
            assert((diag.playableMask() & (1u << idx)) == 0u);
        } else if (op == 2u) {
            // Delete with leftover .bak remove fail -> CleanupPending!
            fs.files[audioSlotOfficialPath(sid)] = adp;
            fs.files[audioSlotBakPath(sid)] = adp;
            fs.failRemoveAt = 2;
            assert(deleteCustomAudioSlot(fs, sid, sm) == CommitResult::Success);
            fs.clearFaults();
            diag.refreshSlot(fs, sid, false);
            assert(diag.slotState(sid) == AudioSlotState::CleanupPending);
            assert((diag.pendingCleanupMask() & (1u << idx)) != 0u);
        } else {
            // Recovery run cleans pending cleanup/recovery across all 5 slots!
            const auto rep = recoverAllAudioSlots(fs, RecoveryMode::RepairAllowed);
            diag.noteRecoveryComplete(fs, rep);
            assert(diag.pendingCleanupMask() == 0u);
            assert(diag.pendingRecoveryMask() == 0u);
        }
    }
}

} // namespace

int main() {
    testB30All12AudioDiagnosticsScenarios();
    testB30Stress1000LiveDiagnosticsRefreshes();
    std::printf("audio_diagnostics_test: ALL PASS (B30 all 12 scenarios, 0-write health inspect, 1k live refreshes)\n");
    return 0;
}
