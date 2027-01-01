#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <string>
#include <vector>
#include "../src/audio_upload_session.h"
#include "support/faulty_audio_fs.h"

using namespace aquarium;
using aquarium_test::FaultyAudioFS;
using aquarium_test::makeValidAdp;

namespace {

bool uploadStreamed(FaultyAudioFS &fs, StorageState st, bool bakerBusy,
                    const char *slot, const std::vector<uint8_t> &payload,
                    size_t chunkSize, AudioUploadError &errOut) {
    AudioUploadSession sess;
    if (!sess.begin(fs, st, bakerBusy, slot, payload.size())) {
        errOut = sess.error();
        return false;
    }
    size_t pos = 0;
    while (pos < payload.size()) {
        const size_t n = std::min<size_t>(chunkSize, payload.size() - pos);
        if (!sess.writeChunk(payload.data() + pos, n)) {
            errOut = sess.error();
            return false;
        }
        pos += n;
    }
    const bool ok = sess.commit();
    errOut = sess.error();
    return ok;
}

void testAllFiveSlotsAndFragmentedHeaders() {
    FaultyAudioFS fs;
    const char *slots[5] = {"bgm", "bgm2", "bgm3", "alarm", "greet"};
    const size_t chunkSizes[5] = {1u, 3u, 7u, 15u, 512u}; // Split header across 1B/3B/7B/15B!
    for (int i = 0; i < 5; ++i) {
        const auto payload = makeValidAdp(i == 4 ? 2000u : 8000u, uint8_t(0x20 + i), i != 4);
        AudioUploadError err = AudioUploadError::Ok;
        assert(uploadStreamed(fs, StorageState::Ready, false, slots[i], payload, chunkSizes[i], err));
        assert(err == AudioUploadError::Ok);
        const auto sid = parseAudioSlotName(slots[i]);
        assert(fs.files[audioSlotOfficialPath(sid)] == payload);
        assert(!fs.exists(audioSlotTmpPath(sid)));
        assert(!fs.exists(audioSlotBakPath(sid)));
    }
}

void testHeaderValidationAndUnknownSlots() {
    FaultyAudioFS fs;
    const auto origBgm1 = makeValidAdp(4000u, 0xAAu);
    AudioUploadError err = AudioUploadError::Ok;
    assert(uploadStreamed(fs, StorageState::Ready, false, "bgm", origBgm1, 256u, err));

    // Unknown slots NEVER touch BGM1!
    for (const char *badSlot : {"", "bgm4", "sfx", "../bgm", "unknown"}) {
        assert(!uploadStreamed(fs, StorageState::Ready, false, badSlot, origBgm1, 256u, err));
        assert(err == AudioUploadError::InvalidSlot);
    }
    assert(fs.files[audioSlotOfficialPath(AudioSlotId::Bgm1)] == origBgm1);

    // Bad magic (split 1-byte chunks)
    {
        auto bad = makeValidAdp(4000u, 0x11u);
        bad[0] = 'X';
        assert(!uploadStreamed(fs, StorageState::Ready, false, "bgm", bad, 1u, err));
        assert(err == AudioUploadError::FormatUnsupported);
        assert(fs.files[audioSlotOfficialPath(AudioSlotId::Bgm1)] == origBgm1);
    }
    // Wrong sample rate (44100 Hz)
    {
        auto bad = makeValidAdp(4000u, 0x12u);
        bad[4] = 0x44; bad[5] = 0xAC; bad[6] = 0; bad[7] = 0;
        assert(!uploadStreamed(fs, StorageState::Ready, false, "bgm", bad, 5u, err));
        assert(err == AudioUploadError::FormatUnsupported);
    }
    // Non-zero reserved field
    {
        auto bad = makeValidAdp(4000u, 0x13u);
        bad[14] = 1u;
        assert(!uploadStreamed(fs, StorageState::Ready, false, "bgm", bad, 64u, err));
        assert(err == AudioUploadError::FormatUnsupported);
    }
    // Integer overflow attempt in totalSamples (0xFFFFFFFF)
    {
        auto bad = makeValidAdp(4000u, 0x14u);
        bad[8] = bad[9] = bad[10] = bad[11] = 0xFFu;
        assert(!uploadStreamed(fs, StorageState::Ready, false, "bgm", bad, 64u, err));
        assert(err == AudioUploadError::FileTooLarge);
    }
    // Too short (< 128 samples / < 80 bytes)
    {
        auto bad = makeValidAdp(64u, 0x15u);
        assert(!uploadStreamed(fs, StorageState::Ready, false, "bgm", bad, 64u, err));
        assert(err == AudioUploadError::FileTooShort);
    }
    // File truncated relative to header totalSamples
    {
        auto bad = makeValidAdp(4000u, 0x16u);
        bad.resize(bad.size() - 50u);
        assert(!uploadStreamed(fs, StorageState::Ready, false, "bgm", bad, 128u, err));
        assert(err == AudioUploadError::FileCorrupt);
    }
    // File has extra trailing garbage relative to header totalSamples
    {
        auto bad = makeValidAdp(4000u, 0x17u);
        bad.push_back(0x99u);
        assert(!uploadStreamed(fs, StorageState::Ready, false, "bgm", bad, 128u, err));
        assert(err == AudioUploadError::FileCorrupt);
    }
    // Exceeds Greet slot limit (65536 B)
    {
        auto big = makeValidAdp(150000u, 0x18u, false); // ~75 KB > 64 KB
        assert(!uploadStreamed(fs, StorageState::Ready, false, "greet", big, 1024u, err));
        assert(err == AudioUploadError::FileTooLarge);
    }
    // Baker busy & storage error MUST keep original file intact!
    assert(!uploadStreamed(fs, StorageState::Ready, true, "bgm", makeValidAdp(4000u, 0x22u), 256u, err));
    assert(err == AudioUploadError::BakerBusy);
    assert(!uploadStreamed(fs, StorageState::MountFailed, false, "bgm", makeValidAdp(4000u, 0x22u), 256u, err));
    assert(err == AudioUploadError::StorageNotReady);
    assert(fs.files[audioSlotOfficialPath(AudioSlotId::Bgm1)] == origBgm1);
}

void testFailureAtEveryStagePreservesOriginal() {
    FaultyAudioFS fs;
    const auto orig = makeValidAdp(6000u, 0x55u);
    const auto replacement = makeValidAdp(8000u, 0x77u);
    const auto otherSlot = makeValidAdp(3000u, 0x33u);
    AudioUploadError err = AudioUploadError::Ok;
    assert(uploadStreamed(fs, StorageState::Ready, false, "bgm", orig, 512u, err));
    assert(uploadStreamed(fs, StorageState::Ready, false, "alarm", otherSlot, 512u, err));

    const char *bgmPath = audioSlotOfficialPath(AudioSlotId::Bgm1);
    const char *alarmPath = audioSlotOfficialPath(AudioSlotId::Alarm);

    // 1. openWrite failure
    fs.failOpenWriteAt = 1;
    assert(!uploadStreamed(fs, StorageState::Ready, false, "bgm", replacement, 512u, err));
    assert(err == AudioUploadError::CreateFailed);
    assert(fs.files[bgmPath] == orig && fs.files[alarmPath] == otherSlot);

    // 2. Partial write failure mid-stream
    fs.failWriteAt = 3;
    fs.partialNextWrite = true;
    assert(!uploadStreamed(fs, StorageState::Ready, false, "bgm", replacement, 512u, err));
    assert(err == AudioUploadError::WriteFailed);
    assert(fs.files[bgmPath] == orig && !fs.exists(audioSlotTmpPath(AudioSlotId::Bgm1)));

    // 3. closeWrite failure
    fs.failCloseWriteAt = 1;
    assert(!uploadStreamed(fs, StorageState::Ready, false, "bgm", replacement, 512u, err));
    assert(err == AudioUploadError::WriteFailed);
    assert(fs.files[bgmPath] == orig);

    // 4. Rename #1 (.adp -> .bak) failure
    fs.failRenameAt = 1;
    assert(!uploadStreamed(fs, StorageState::Ready, false, "bgm", replacement, 512u, err));
    assert(err == AudioUploadError::CommitFailed);
    assert(fs.files[bgmPath] == orig && !fs.exists(audioSlotTmpPath(AudioSlotId::Bgm1)));

    // 5. Rename #2 (.tmp -> .adp) failure -> rolls back .bak -> .adp cleanly!
    fs.failRenameAt = 2;
    assert(!uploadStreamed(fs, StorageState::Ready, false, "bgm", replacement, 512u, err));
    assert(err == AudioUploadError::CommitFailed);
    assert(fs.files[bgmPath] == orig && !fs.exists(audioSlotBakPath(AudioSlotId::Bgm1)));

    // 6. Mid-upload abort (browser closed / Wi-Fi dropped) -> keeps orig & cleans .tmp!
    {
        AudioUploadSession sess;
        assert(sess.begin(fs, StorageState::Ready, false, "bgm", replacement.size()));
        assert(sess.writeChunk(replacement.data(), 512u));
        sess.abort(AudioUploadError::Aborted);
        assert(!sess.isActive());
        assert(fs.files[bgmPath] == orig && !fs.exists(audioSlotTmpPath(AudioSlotId::Bgm1)));
    }
}

void testBootCrashRecoveryRules() {
    const auto oldGood = makeValidAdp(5000u, 0x10u);
    const auto newGood = makeValidAdp(7000u, 0x90u);
    const std::vector<uint8_t> corrupt = {'A', 'D', 'P', '1', 0, 0, 0};

    // Case 1: Power cut right after moving .adp -> .bak (before .tmp -> .adp); both .bak & .tmp valid -> restores .bak!
    {
        FaultyAudioFS fs;
        fs.files[audioSlotBakPath(AudioSlotId::Bgm2)] = oldGood;
        fs.files[audioSlotTmpPath(AudioSlotId::Bgm2)] = newGood;
        const auto rep = recoverAllAudioSlots(fs);
        assert(rep.restoredFromBak == 1 && rep.validSlots == 1);
        assert(fs.files[audioSlotOfficialPath(AudioSlotId::Bgm2)] == oldGood);
        assert(!fs.exists(audioSlotBakPath(AudioSlotId::Bgm2)));
        assert(!fs.exists(audioSlotTmpPath(AudioSlotId::Bgm2)));
    }
    // Case 2: Official .adp valid + leftover broken .tmp/.bak -> keeps .adp & cleans leftovers!
    {
        FaultyAudioFS fs;
        fs.files[audioSlotOfficialPath(AudioSlotId::Alarm)] = oldGood;
        fs.files[audioSlotTmpPath(AudioSlotId::Alarm)] = corrupt;
        fs.files[audioSlotBakPath(AudioSlotId::Alarm)] = corrupt;
        const auto rep = recoverAllAudioSlots(fs);
        assert(rep.validSlots == 1 && rep.cleanedTempFiles == 2);
        assert(fs.files[audioSlotOfficialPath(AudioSlotId::Alarm)] == oldGood);
        assert(!fs.exists(audioSlotTmpPath(AudioSlotId::Alarm)));
        assert(!fs.exists(audioSlotBakPath(AudioSlotId::Alarm)));
    }
    // Case 3: First-time upload power cut after .tmp completed & verified (no .adp, no .bak) -> promotes .tmp!
    {
        FaultyAudioFS fs;
        fs.files[audioSlotTmpPath(AudioSlotId::Greet)] = newGood;
        const auto rep = recoverAllAudioSlots(fs);
        assert(rep.promotedFromTmp == 1 && rep.validSlots == 1);
        assert(fs.files[audioSlotOfficialPath(AudioSlotId::Greet)] == newGood);
        assert(!fs.exists(audioSlotTmpPath(AudioSlotId::Greet)));
    }
}

void testStress1000UploadsAndInterrupts() {
    // Section 10.4 Stress: 1,000 randomized audio uploads, aborts, faults & power-cut recoveries (fixed seed)!
    std::mt19937 rng(0xA0D10439u);
    FaultyAudioFS fs;
    const char *slotNames[5] = {"bgm", "bgm2", "bgm3", "alarm", "greet"};
    std::vector<uint8_t> oracle[5];
    bool hasOracle[5]{};

    for (int iter = 0; iter < 1000; ++iter) {
        const int sIdx = int(rng() % 5u);
        const auto sid = static_cast<AudioSlotId>(sIdx);
        const uint32_t samples = (sid == AudioSlotId::Greet)
            ? (1000u + (rng() % 6000u))
            : (2000u + (rng() % 12000u));
        const auto candidate = makeValidAdp(samples, uint8_t(iter & 0xFF), sid != AudioSlotId::Greet);
        const uint32_t mode = rng() % 10u;

        if (mode < 4u) {
            // Normal successful upload with random chunk size (1..1024 B)
            const size_t ch = 1u + (rng() % 1024u);
            AudioUploadError err = AudioUploadError::Ok;
            assert(uploadStreamed(fs, StorageState::Ready, false, slotNames[sIdx], candidate, ch, err));
            oracle[sIdx] = candidate;
            hasOracle[sIdx] = true;
        } else if (mode < 6u) {
            // Aborted mid-stream
            AudioUploadSession sess;
            assert(sess.begin(fs, StorageState::Ready, false, slotNames[sIdx], candidate.size()));
            const size_t cut = 1u + (rng() % (candidate.size() / 2u));
            sess.writeChunk(candidate.data(), cut);
            sess.abort();
        } else if (mode < 8u) {
            // Fault injected during write or rename
            if (rng() & 1u) fs.failWriteAt = 1 + int(rng() % 4u);
            else fs.failRenameAt = 1 + int(rng() % 2u);
            AudioUploadError err = AudioUploadError::Ok;
            const bool ok = uploadStreamed(fs, StorageState::Ready, false, slotNames[sIdx], candidate, 256u, err);
            fs.failWriteAt = 0;
            fs.failRenameAt = 0;
            if (ok) {
                oracle[sIdx] = candidate;
                hasOracle[sIdx] = true;
            }
        } else {
            // Simulated power cut mid-commit + boot recovery!
            if (hasOracle[sIdx]) {
                fs.files[audioSlotBakPath(sid)] = oracle[sIdx];
                fs.files.erase(audioSlotOfficialPath(sid));
                fs.files[audioSlotTmpPath(sid)] = candidate;
                recoverAllAudioSlots(fs);
                // Must recover exact previous oracle[sIdx] with zero leftover temp files!
                assert(fs.files[audioSlotOfficialPath(sid)] == oracle[sIdx]);
                assert(!fs.exists(audioSlotTmpPath(sid)) && !fs.exists(audioSlotBakPath(sid)));
            }
        }

        // Invariant check across ALL 5 slots!
        for (int k = 0; k < 5; ++k) {
            const auto kSid = static_cast<AudioSlotId>(k);
            const char *p = audioSlotOfficialPath(kSid);
            if (hasOracle[k]) {
                assert(fs.exists(p));
                assert(fs.files[p] == oracle[k]);
                assert(verifyAdpFileOnFs(fs, p, audioSlotMaxBytes(kSid)) == AudioUploadError::Ok);
            } else {
                assert(!fs.exists(p));
            }
        }
    }
}

} // namespace

int main() {
    testAllFiveSlotsAndFragmentedHeaders();
    testHeaderValidationAndUnknownSlots();
    testFailureAtEveryStagePreservesOriginal();
    testBootCrashRecoveryRules();
    testStress1000UploadsAndInterrupts();
    std::printf("audio_upload_test: ALL PASS (5 slots, fragmented headers, overflow/corrupt guards, stage rollback, crash recovery, 1k stress)\n");
    return 0;
}
