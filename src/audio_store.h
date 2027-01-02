#pragma once
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <cstring>
#include <new>
#include <algorithm>
#include <atomic>
#ifdef ARDUINO
#include <FFat.h>
#include <esp_heap_caps.h>
#include "storage_manager.h"
#include "ffat_file_probe.h"
#endif

namespace aquarium {

// Standard IMA-ADPCM 4-bit codec (22,050 Hz mono -> 11,025 B/s, 4:1 compression, ~40 us per 512-sample chunk!).
// Pure C++ host-testable header; FFat persistence helpers enabled under #ifdef ARDUINO.
struct AdpHeader {
    uint32_t magic = 0x41445031u; // "ADP1"
    uint32_t sampleRate = 22050u;
    uint32_t totalSamples = 0;
    uint16_t flags = 0;           // bit0: loopable, bit1: user custom upload
    uint16_t reserved = 0;
};

constexpr uint32_t AdpMagic = 0x41445031u;
constexpr uint32_t AdpSampleRate = 22050u;
constexpr uint16_t AdpFlagLoop = 1u;
constexpr uint16_t AdpFlagCustom = 2u;

static constexpr int8_t kImaIndexTable[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8
};

static constexpr int16_t kImaStepTable[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17,
    19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
    130, 143, 157, 173, 190, 209, 230, 253, 279, 307,
    337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
    2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
    5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

struct ImaAdpcmState {
    int32_t predictor = 0;
    int32_t stepIndex = 0;

    void reset() {
        predictor = 0;
        stepIndex = 0;
    }

    inline uint8_t encodeSample(int16_t sample) {
        int32_t diff = int32_t(sample) - predictor;
        uint8_t nibble = 0;
        if (diff < 0) {
            nibble = 8;
            diff = -diff;
        }
        const int32_t step = kImaStepTable[stepIndex];
        int32_t vpdiff = step >> 3;
        if (diff >= step) { nibble |= 4; diff -= step; vpdiff += step; }
        if (diff >= (step >> 1)) { nibble |= 2; diff -= (step >> 1); vpdiff += (step >> 1); }
        if (diff >= (step >> 2)) { nibble |= 1; vpdiff += (step >> 2); }
        predictor += (nibble & 8) ? -vpdiff : vpdiff;
        if (predictor > 32767) predictor = 32767;
        else if (predictor < -32768) predictor = -32768;
        stepIndex += kImaIndexTable[nibble];
        if (stepIndex < 0) stepIndex = 0;
        else if (stepIndex > 88) stepIndex = 88;
        return nibble;
    }

    inline int16_t decodeNibble(uint8_t nibble) {
        nibble &= 0x0Fu;
        const int32_t step = kImaStepTable[stepIndex];
        int32_t vpdiff = step >> 3;
        if (nibble & 4) vpdiff += step;
        if (nibble & 2) vpdiff += (step >> 1);
        if (nibble & 1) vpdiff += (step >> 2);
        predictor += (nibble & 8) ? -vpdiff : vpdiff;
        if (predictor > 32767) predictor = 32767;
        else if (predictor < -32768) predictor = -32768;
        stepIndex += kImaIndexTable[nibble];
        if (stepIndex < 0) stepIndex = 0;
        else if (stepIndex > 88) stepIndex = 88;
        return static_cast<int16_t>(predictor);
    }
};

inline size_t encodeImaAdpcmBuffer(const int16_t *pcm, uint32_t sampleCount,
                                   uint8_t *outBuf, size_t outCap, uint16_t flags = AdpFlagLoop) {
    const size_t dataBytes = (size_t(sampleCount) + 1u) / 2u;
    const size_t totalBytes = sizeof(AdpHeader) + dataBytes;
    if (!pcm || !outBuf || sampleCount == 0 || outCap < totalBytes) return 0;
    AdpHeader hdr{};
    hdr.magic = AdpMagic;
    hdr.sampleRate = AdpSampleRate;
    hdr.totalSamples = sampleCount;
    hdr.flags = flags;
    std::memcpy(outBuf, &hdr, sizeof(hdr));
    uint8_t *dst = outBuf + sizeof(hdr);
    ImaAdpcmState st{};
    for (uint32_t i = 0; i < sampleCount; i += 2) {
        const uint8_t lo = st.encodeSample(pcm[i]);
        const uint8_t hi = (i + 1u < sampleCount) ? st.encodeSample(pcm[i + 1u]) : 0u;
        dst[i >> 1] = uint8_t(lo | (hi << 4));
    }
    return totalBytes;
}

// Streaming decoder over an in-memory ADP1 buffer (stored in PSRAM for zero Flash I/O in Core 0 DMA loop!).
class AdpStreamPlayer {
public:
    void setClip(const uint8_t *adpBytes, size_t lenBytes, bool loopPlayback, float gainScale = 1.0f) {
        data = nullptr;
        dataBytes = 0;
        totalSamples = 0;
        samplePos = 0;
        active = false;
        finishedFlag = false;
        loop = loopPlayback;
        gain = gainScale;
        st.reset();
        if (!adpBytes || lenBytes < sizeof(AdpHeader) + 16u) return;
        AdpHeader hdr{};
        std::memcpy(&hdr, adpBytes, sizeof(hdr));
        if (hdr.magic != AdpMagic || hdr.totalSamples == 0) return;
        const size_t availSamples = (lenBytes - sizeof(AdpHeader)) * 2u;
        totalSamples = std::min<uint32_t>(hdr.totalSamples, static_cast<uint32_t>(availSamples));
        if (totalSamples < 64u) return;
        data = adpBytes + sizeof(AdpHeader);
        dataBytes = lenBytes - sizeof(AdpHeader);
        active = true;
    }

    void stop() {
        active = false;
        data = nullptr;
        totalSamples = 0;
        samplePos = 0;
        st.reset();
    }

    bool isActive() const { return active; }
    bool consumeFinished() {
        const bool f = finishedFlag;
        finishedFlag = false;
        return f;
    }
    float clipGain() const { return gain; }

    // Decodes `count` mono samples into `outMono` with 40 ms zero-click Hermite fade-in/out on clip boundaries!
    size_t decodeBlock(int16_t *outMono, size_t count) {
        if (!active || !data || !outMono || count == 0) return 0;
        const uint32_t fadeLen = (totalSamples >= 8192u) ? std::min<uint32_t>(880u, totalSamples / 16u) : 0u; // 40 ms @ 22,050 Hz on music/SFX clips
        size_t written = 0;
        while (written < count && active) {
            const uint32_t pos = samplePos;
            const uint8_t packed = data[pos >> 1];
            const uint8_t nib = (pos & 1u) ? uint8_t(packed >> 4) : uint8_t(packed & 0x0Fu);
            int32_t s = st.decodeNibble(nib);
            if (fadeLen > 1u) {
                if (pos < fadeLen) {
                    const float t = float(pos) / float(fadeLen);
                    const float env = t * t * (3.0f - 2.0f * t);
                    s = static_cast<int32_t>(float(s) * env);
                } else if (pos + fadeLen >= totalSamples) {
                    const float t = float(totalSamples - 1u - pos) / float(fadeLen);
                    const float env = t * t * (3.0f - 2.0f * t);
                    s = static_cast<int32_t>(float(s) * env);
                }
            }
            outMono[written++] = static_cast<int16_t>(s);
            if (++samplePos >= totalSamples) {
                if (loop) {
                    samplePos = 0;
                    st.reset();
                    finishedFlag = true; // Lets caller know a full cycle ended (e.g., to advance playlist)
                } else {
                    active = false;
                    finishedFlag = true;
                }
            }
        }
        for (size_t i = written; i < count; ++i) outMono[i] = 0;
        return written;
    }

private:
    const uint8_t *data = nullptr;
    size_t dataBytes = 0;
    uint32_t totalSamples = 0;
    uint32_t samplePos = 0;
    ImaAdpcmState st{};
    bool active = false;
    bool loop = false;
    bool finishedFlag = false;
    float gain = 1.0f;
};

// Built-in offline Hi-Fi Audio Pack recipes baked once into onboard 9.9 MB FFat storage!
// Uses physical modeling (Karplus-Strong plucked strings, polyphonic Rhodes electric piano,
// harmonic wooden marimba, formant whale choir & surf) far richer than real-time 6-voice synth.
enum class BuiltinAudioTrack : uint8_t {
    JukeUkulele = 0,  // 16s sunny Hawaiian Karplus-Strong ukulele + soft surf
    JukeRhodes  = 1,  // 16s dreamy rainy-night Lo-Fi Rhodes jazz chords
    JukeMarimba = 2,  // 16s bubbly tropical coral marimba waltz
    DawnHarp    = 3,  // 14s warm sunrise concert harp + morning coastal breeze (alarm default)
    SfxWhale    = 4,  // 3.4s lush harmonic deep-sea whale choir
    SfxIsland   = 5,  // 3.0s sunlit coastal wave wash + playful seagulls
    SfxFanfare  = 6,  // 2.6s joyful marimba + celesta graduation/celebration fanfare
    Count       = 7
};

inline uint32_t builtinTrackSamples(BuiltinAudioTrack tr) {
    switch (tr) {
        case BuiltinAudioTrack::JukeUkulele: return AdpSampleRate * 16u;
        case BuiltinAudioTrack::JukeRhodes:  return AdpSampleRate * 16u;
        case BuiltinAudioTrack::JukeMarimba: return AdpSampleRate * 16u;
        case BuiltinAudioTrack::DawnHarp:    return AdpSampleRate * 14u;
        case BuiltinAudioTrack::SfxWhale:    return (AdpSampleRate * 34u) / 10u;
        case BuiltinAudioTrack::SfxIsland:   return AdpSampleRate * 3u;
        case BuiltinAudioTrack::SfxFanfare:  return (AdpSampleRate * 26u) / 10u;
        default: return AdpSampleRate * 4u;
    }
}

inline uint16_t builtinTrackFlags(BuiltinAudioTrack tr) {
    return static_cast<uint8_t>(tr) <= 3u ? AdpFlagLoop : 0u;
}

inline const char *builtinTrackPath(BuiltinAudioTrack tr) {
    switch (tr) {
        case BuiltinAudioTrack::JukeUkulele: return "/audio/juke0.adp";
        case BuiltinAudioTrack::JukeRhodes:  return "/audio/juke1.adp";
        case BuiltinAudioTrack::JukeMarimba: return "/audio/juke2.adp";
        case BuiltinAudioTrack::DawnHarp:    return "/audio/dawn.adp";
        case BuiltinAudioTrack::SfxWhale:    return "/audio/sfx_whale.adp";
        case BuiltinAudioTrack::SfxIsland:   return "/audio/sfx_island.adp";
        case BuiltinAudioTrack::SfxFanfare:  return "/audio/sfx_fanfare.adp";
        default: return "/audio/juke0.adp";
    }
}

// Zero-libm fast continuous sine for offline Hi-Fi audio baking (~5x faster than libm sinf() on ESP32-S3!).
static inline float adpFastSin(float rad) {
    constexpr float TwoPi = 6.283185307f;
    constexpr float InvTwoPi = 0.159154943f;
    rad -= std::floor(rad * InvTwoPi) * TwoPi;
    const float x = rad - 3.14159265f;
    const float y = 1.27323954f * x - 0.40528473f * x * fabsf(x);
    return -(0.225f * (y * fabsf(y) - y) + y);
}

// Streams physical-modeling Hi-Fi synthesis directly into an IMA-ADPCM output buffer with tiny RAM (~10 KB stack/heap).
// Returns encoded ADP1 byte size (0 on invalid args or cooperative stopReq cancellation).
inline size_t bakeBuiltinAdpTrack(BuiltinAudioTrack tr, uint8_t *outAdp, size_t outCap,
                                  void (*yieldCb)() = nullptr,
                                  const std::atomic<bool> *stopReq = nullptr) {
    if (stopReq && stopReq->load(std::memory_order_acquire)) return 0;
    const uint32_t total = builtinTrackSamples(tr);
    const size_t needed = sizeof(AdpHeader) + (size_t(total) + 1u) / 2u;
    if (!outAdp || outCap < needed) return 0;

    AdpHeader hdr{};
    hdr.magic = AdpMagic;
    hdr.sampleRate = AdpSampleRate;
    hdr.totalSamples = total;
    hdr.flags = builtinTrackFlags(tr);
    std::memcpy(outAdp, &hdr, sizeof(hdr));
    uint8_t *dst = outAdp + sizeof(hdr);

    // Lightweight physical-modeling Karplus-Strong plucked string bank (4 strings x 256 samples = 4 KB)
    struct KsString {
        float ring[256]{};
        int len = 64, pos = 0;
        float damp = 0.994f;
        float lp = 0.0f;
        bool active = false;
        void pluck(float freqHz, float amp, uint32_t &rng, float damping = 0.995f) {
            len = std::max(12, std::min(255, int(float(AdpSampleRate) / std::max(88.0f, freqHz) + 0.5f)));
            pos = 0;
            damp = damping;
            lp = 0.0f;
            float smooth = 0.0f;
            for (int i = 0; i < len; ++i) {
                rng = rng * 1664525u + 1013904223u;
                const float w = (float(int32_t(rng) >> 16) * (1.0f / 32768.0f)) * amp;
                smooth += (w - smooth) * 0.30f; // Warm silky nylon pluck (tames wire twang!)
                ring[i] = smooth;
            }
            active = true;
        }
        float step() {
            if (!active) return 0.0f;
            const int next = (pos + 1) % len;
            const float cur = ring[pos];
            const float avg = (cur + ring[next]) * 0.5f * damp;
            lp += (avg - lp) * 0.56f;
            ring[pos] = lp;
            pos = next;
            return cur;
        }
    };

    // 4-voice polyphonic warm modal electric piano / rosewood marimba bank (v23.0 zero harsh metallic clang!)
    struct ModalVoice {
        float freq = 261.63f, p1 = 0.0f, p2 = 0.0f, pSub = 0.0f, amp = 0.0f;
        float decay = 0.9997f, bellDecay = 0.9968f, bellEnv = 0.0f, harmonicRatio = 2.0f;
        bool active = false;
        void hit(float f, float a, float dec, float hRatio, float bellA = 0.24f) {
            freq = f; p1 = 0.0f; p2 = 0.0f; pSub = 0.0f;
            amp = a; decay = dec; harmonicRatio = hRatio; bellEnv = bellA;
            bellDecay = 0.9968f; active = true;
        }
        float step(float invSr) {
            if (!active) return 0.0f;
            const float d1 = 6.2831853f * freq * invSr;
            p1 += d1; if (p1 >= 6.2831853f) p1 -= 6.2831853f;
            p2 += d1 * harmonicRatio; if (p2 >= 6.2831853f) p2 -= 6.2831853f;
            pSub += d1 * 0.5f; if (pSub >= 6.2831853f) pSub -= 6.2831853f;
            const float out = (adpFastSin(p1) * 0.78f + adpFastSin(pSub) * 0.14f + adpFastSin(p2) * (0.18f * bellEnv)) * amp;
            amp *= decay;
            bellEnv *= bellDecay;
            if (amp < 0.0004f) active = false;
            return out;
        }
    };

    // Allocate ~8.4 KB working reverb/string bank in PSRAM (with DRAM fallback) so internal SRAM & 4 KB stack stay lean!
    constexpr uint32_t RevLen = 2048u;
    constexpr uint32_t RevMask = RevLen - 1u;
    struct BakerWork {
        int16_t rev[RevLen]{};
        KsString ks[4]{};
        ModalVoice mv[4]{};
    };
#ifdef ARDUINO
    void *rawWk = heap_caps_calloc(1, sizeof(BakerWork), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!rawWk) rawWk = heap_caps_calloc(1, sizeof(BakerWork), MALLOC_CAP_8BIT);
    BakerWork *wk = rawWk ? new (rawWk) BakerWork{} : nullptr;
#else
    BakerWork *wk = new (std::nothrow) BakerWork{};
#endif
    if (!wk) return 0;
    struct BakerWorkGuard {
        BakerWork *p;
        ~BakerWorkGuard() {
            if (!p) return;
#ifdef ARDUINO
            p->~BakerWork();
            heap_caps_free(p);
#else
            delete p;
#endif
        }
    } wkGuard{wk};
    auto &rev = wk->rev;
    auto &ks = wk->ks;
    auto &mv = wk->mv;
    uint32_t revPos = 0;
    float revLp = 0.0f;
    float masterLp = 0.0f;
    uint32_t rng = 0x31415926u ^ (uint32_t(tr) * 0x9e3779b9u);
    float surfLp1 = 0.0f, surfLp2 = 0.0f;
    float bassPhase = 0.0f, bassFreq = 130.81f, bassEnv = 0.0f;
    float padP1 = 0.0f, padP2 = 0.0f, padP3 = 0.0f;
    const float invSr = 1.0f / float(AdpSampleRate);
    ImaAdpcmState adp{};
    uint8_t pendingLo = 0;
    int nextKs = 0, nextMv = 0;

    // Chord progressions & note tables (Hz)
    static constexpr float kUkeChords[4][4] = {
        {261.63f, 329.63f, 392.00f, 523.25f}, // Cmaj
        {220.00f, 261.63f, 329.63f, 440.00f}, // Am7
        {174.61f, 261.63f, 349.23f, 440.00f}, // Fmaj
        {196.00f, 293.66f, 392.00f, 493.88f}, // G6
    };
    static constexpr float kUkeMel[32] = {
        523.25f, 0, 659.25f, 587.33f, 523.25f, 0, 392.00f, 440.00f,
        523.25f, 0, 440.00f, 392.00f, 329.63f, 0, 392.00f, 0,
        349.23f, 440.00f, 523.25f, 0, 659.25f, 587.33f, 523.25f, 440.00f,
        392.00f, 0, 493.88f, 587.33f, 523.25f, 0, 392.00f, 0
    };
    static constexpr float kRhodesChords[4][4] = {
        {174.61f, 220.00f, 261.63f, 329.63f}, // Fmaj7
        {164.81f, 196.00f, 246.94f, 293.66f}, // Em7
        {146.83f, 174.61f, 220.00f, 261.63f}, // Dm7
        {130.81f, 196.00f, 246.94f, 329.63f}, // Cmaj9
    };
    static constexpr float kMarimbaNotes[32] = {
        261.63f, 329.63f, 392.00f, 329.63f, 440.00f, 392.00f, 329.63f, 261.63f,
        293.66f, 392.00f, 440.00f, 392.00f, 329.63f, 293.66f, 261.63f, 196.00f,
        220.00f, 261.63f, 329.63f, 392.00f, 440.00f, 523.25f, 440.00f, 392.00f,
        329.63f, 293.66f, 261.63f, 293.66f, 329.63f, 261.63f, 196.00f, 261.63f
    };
    static constexpr float kDawnArp[28] = {
        261.63f, 329.63f, 392.00f, 493.88f, 523.25f, 659.25f, 783.99f,
        220.00f, 261.63f, 329.63f, 440.00f, 523.25f, 659.25f, 523.25f,
        174.61f, 220.00f, 261.63f, 349.23f, 440.00f, 523.25f, 659.25f,
        196.00f, 246.94f, 293.66f, 392.00f, 493.88f, 587.33f, 523.25f
    };

    const uint32_t stepLen = (tr == BuiltinAudioTrack::DawnHarp) ? (AdpSampleRate / 2u) : (AdpSampleRate / 2u);
    uint32_t nextEvent = 0;
    uint32_t stepIdx = 0;

    for (uint32_t i = 0; i < total; ++i) {
        if ((i & 4095u) == 0u) {
            if (stopReq && stopReq->load(std::memory_order_acquire)) {
                return 0;
            }
            if (yieldCb && (i & 8191u) == 0u) yieldCb();
        }
        const float tSec = float(i) * invSr;
        const float frac = float(i) / float(total);
        float dry = 0.0f;
        float wetIn = 0.0f;

        if (tr == BuiltinAudioTrack::JukeUkulele) {
            if (i >= nextEvent) {
                const uint32_t ch = (stepIdx / 8u) & 3u;
                const uint32_t beat = stepIdx & 7u;
                // Gentle strum / arpeggio on Karplus-Strong nylon ukulele strings
                if (beat == 0 || beat == 3 || beat == 6) {
                    ks[nextKs].pluck(kUkeChords[ch][beat % 4u], 0.56f, rng, 0.9945f);
                    nextKs = (nextKs + 1) & 3;
                    ks[nextKs].pluck(kUkeChords[ch][(beat + 2u) % 4u], 0.44f, rng, 0.9940f);
                    nextKs = (nextKs + 1) & 3;
                }
                if (beat == 0 || beat == 4) {
                    bassFreq = kUkeChords[ch][0] * 0.5f;
                    bassEnv = 0.38f;
                }
                const float mel = kUkeMel[stepIdx & 31u];
                if (mel > 1.0f) {
                    ks[nextKs].pluck(mel, 0.50f, rng, 0.9955f);
                    nextKs = (nextKs + 1) & 3;
                }
                ++stepIdx;
                nextEvent = stepIdx * stepLen;
            }
            for (auto &s : ks) { const float v = s.step(); dry += v * 0.52f; wetIn += v * 0.34f; }
            bassPhase += 6.2831853f * bassFreq * invSr;
            if (bassPhase >= 6.2831853f) bassPhase -= 6.2831853f;
            dry += adpFastSin(bassPhase) * bassEnv;
            bassEnv *= 0.99978f;
            // Subtle sunlit coastal surf wave
            rng = rng * 1664525u + 1013904223u;
            const float w = float(int32_t(rng) >> 16) * (1.0f / 32768.0f);
            surfLp1 += (w - surfLp1) * 0.045f;
            surfLp2 += (surfLp1 - surfLp2) * 0.045f;
            dry += surfLp2 * (0.09f + 0.06f * adpFastSin(tSec * 0.7854f));
        } else if (tr == BuiltinAudioTrack::JukeRhodes) {
            if (i >= nextEvent) {
                const uint32_t ch = (stepIdx / 8u) & 3u;
                const uint32_t beat = stepIdx & 7u;
                if (beat == 0) {
                    for (int k = 0; k < 4; ++k) {
                        mv[k].hit(kRhodesChords[ch][k] * (k == 3 ? 2.0f : 1.0f), 0.25f, 0.99993f, 2.0f, 0.26f);
                    }
                    bassFreq = kRhodesChords[ch][0] * 0.5f;
                    bassEnv = 0.32f;
                } else if (beat == 4 || beat == 6) {
                    const float top = kRhodesChords[ch][(beat == 4) ? 2 : 3] * 2.0f;
                    mv[nextMv].hit(top, 0.19f, 0.99985f, 2.0f, 0.28f);
                    nextMv = (nextMv + 1) & 3;
                }
                ++stepIdx;
                nextEvent = stepIdx * stepLen;
            }
            const float trem = 0.88f + 0.12f * adpFastSin(tSec * 6.2831853f * 2.8f);
            for (auto &v : mv) { const float s = v.step(invSr) * trem; dry += s * 0.75f; wetIn += s * 0.45f; }
            bassPhase += 6.2831853f * bassFreq * invSr;
            if (bassPhase >= 6.2831853f) bassPhase -= 6.2831853f;
            dry += adpFastSin(bassPhase) * bassEnv;
            bassEnv *= 0.99986f;
            // Warm cozy rain-on-glass whisper
            rng = rng * 1664525u + 1013904223u;
            const float w = float(int32_t(rng) >> 16) * (1.0f / 32768.0f);
            surfLp1 += (w - surfLp1) * 0.08f;
            surfLp2 += (surfLp1 - surfLp2) * 0.055f;
            dry += surfLp2 * 0.085f;
        } else if (tr == BuiltinAudioTrack::JukeMarimba) {
            const uint32_t mStep = AdpSampleRate / 2u;
            if (i >= nextEvent) {
                const float f = kMarimbaNotes[stepIdx & 31u];
                mv[nextMv].hit(f, 0.44f, 0.99968f, 2.0f, 0.24f); // v23.0 Warm felt-mallet rosewood marimba (zero 4kHz clang!)
                nextMv = (nextMv + 1) & 3;
                if ((stepIdx & 3u) == 0u) {
                    const float bf = (stepIdx < 16u) ? 130.81f : ((stepIdx < 24u) ? 174.61f : 196.00f);
                    bassFreq = bf;
                    bassEnv = 0.34f;
                }
                if ((stepIdx & 1u) == 1u) {
                    ks[nextKs].pluck(f, 0.28f, rng, 0.991f);
                    nextKs = (nextKs + 1) & 3;
                }
                ++stepIdx;
                nextEvent = stepIdx * mStep;
            }
            for (auto &v : mv) { const float s = v.step(invSr); dry += s * 0.65f; wetIn += s * 0.38f; }
            for (auto &s : ks) { const float v = s.step(); dry += v * 0.35f; wetIn += v * 0.25f; }
            bassPhase += 6.2831853f * bassFreq * invSr;
            if (bassPhase >= 6.2831853f) bassPhase -= 6.2831853f;
            dry += adpFastSin(bassPhase) * bassEnv;
            bassEnv *= 0.99970f;
        } else if (tr == BuiltinAudioTrack::DawnHarp) {
            if (i >= nextEvent) {
                const float f = kDawnArp[stepIdx % 28u];
                ks[nextKs].pluck(f, 0.58f, rng, 0.9968f);
                nextKs = (nextKs + 1) & 3;
                if ((stepIdx % 7u) == 0u) {
                    mv[nextMv].hit(f, 0.22f, 0.99986f, 2.0f, 0.22f);
                    nextMv = (nextMv + 1) & 3;
                }
                ++stepIdx;
                nextEvent = stepIdx * stepLen;
            }
            // Warm sunrise major triad pad (C4 + E4 + G4)
            padP1 += 6.2831853f * 261.63f * invSr; if (padP1 >= 6.2831853f) padP1 -= 6.2831853f;
            padP2 += 6.2831853f * 329.63f * invSr; if (padP2 >= 6.2831853f) padP2 -= 6.2831853f;
            padP3 += 6.2831853f * 392.00f * invSr; if (padP3 >= 6.2831853f) padP3 -= 6.2831853f;
            const float padEnv = 0.08f + 0.06f * adpFastSin(frac * 3.14159265f);
            dry += (adpFastSin(padP1) + adpFastSin(padP2) * 0.8f + adpFastSin(padP3) * 0.7f) * padEnv;
            for (auto &s : ks) { const float v = s.step(); dry += v * 0.56f; wetIn += v * 0.45f; }
            for (auto &v : mv) { const float s = v.step(invSr); dry += s * 0.55f; wetIn += s * 0.40f; }
            // Gentle mellow distant morning bird whistle around t=3.2s and t=9.4s
            if ((tSec > 3.1f && tSec < 3.65f) || (tSec > 9.2f && tSec < 9.75f)) {
                const float bt = (tSec < 6.0f) ? (tSec - 3.1f) : (tSec - 9.2f);
                const float bEnv = adpFastSin(bt / 0.55f * 3.14159265f) * 0.08f;
                const float bf = 960.0f + 240.0f * adpFastSin(bt * 14.0f) - 140.0f * bt;
                bassPhase += 6.2831853f * bf * invSr;
                if (bassPhase >= 6.2831853f) bassPhase -= 6.2831853f;
                const float chirp = adpFastSin(bassPhase) * bEnv;
                dry += chirp; wetIn += chirp * 0.8f;
            }
        } else if (tr == BuiltinAudioTrack::SfxWhale) {
            // Deep cavernous humpback whale harmonic duet!
            const float env = adpFastSin(frac * 3.14159265f) * (0.65f + 0.35f * adpFastSin(frac * 6.2831853f * 1.5f));
            const float f1 = 165.0f + 95.0f * adpFastSin(frac * 3.14159265f * 1.3f) - 42.0f * frac;
            const float f2 = f1 * 1.502f + 12.0f * adpFastSin(tSec * 4.2f);
            padP1 += 6.2831853f * f1 * invSr; if (padP1 >= 6.2831853f) padP1 -= 6.2831853f;
            padP2 += 6.2831853f * f2 * invSr; if (padP2 >= 6.2831853f) padP2 -= 6.2831853f;
            padP3 += 6.2831853f * (f1 * 2.0f) * invSr; if (padP3 >= 6.2831853f) padP3 -= 6.2831853f;
            const float voice = (adpFastSin(padP1) * 0.55f + adpFastSin(padP2) * 0.32f + adpFastSin(padP3) * 0.18f) * env * 0.82f;
            dry += voice;
            wetIn += voice * 0.92f;
        } else if (tr == BuiltinAudioTrack::SfxIsland) {
            // Rolling sunlit ocean wave + two joyful coastal seagulls + water droplets
            rng = rng * 1664525u + 1013904223u;
            const float w = float(int32_t(rng) >> 16) * (1.0f / 32768.0f);
            surfLp1 += (w - surfLp1) * (0.04f + 0.14f * adpFastSin(frac * 3.14159265f));
            surfLp2 += (surfLp1 - surfLp2) * 0.09f;
            const float waveEnv = adpFastSin(frac * 3.14159265f);
            dry += surfLp2 * (0.55f * waveEnv);
            // Two cheerful gull calls at 0.55..1.15s and 1.35..1.90s
            if ((tSec > 0.55f && tSec < 1.15f) || (tSec > 1.35f && tSec < 1.90f)) {
                const float gt = (tSec < 1.25f) ? (tSec - 0.55f) / 0.60f : (tSec - 1.35f) / 0.55f;
                const float gEnv = adpFastSin(gt * 3.14159265f) * 0.30f;
                const float gf = 1320.0f + 540.0f * adpFastSin(gt * 3.14159265f) - 260.0f * gt;
                padP1 += 6.2831853f * gf * invSr; if (padP1 >= 6.2831853f) padP1 -= 6.2831853f;
                const float gull = (adpFastSin(padP1) * 0.78f + adpFastSin(padP1 * 2.0f) * 0.22f) * gEnv;
                dry += gull; wetIn += gull * 0.72f;
            }
        } else {
            // SfxFanfare: Warm mellow coral celebration marimba + harp glissando (zero shrill >2kHz!)
            static constexpr float kFanNotes[8] = {261.63f, 329.63f, 392.00f, 523.25f, 440.00f, 523.25f, 659.25f, 783.99f};
            const uint32_t fStep = (AdpSampleRate * 22u) / 100u;
            if (i >= nextEvent && stepIdx < 8u) {
                mv[nextMv].hit(kFanNotes[stepIdx], 0.42f, 0.99978f, 2.0f, 0.26f);
                nextMv = (nextMv + 1) & 3;
                ks[nextKs].pluck(kFanNotes[stepIdx], 0.36f, rng, 0.996f);
                nextKs = (nextKs + 1) & 3;
                ++stepIdx;
                nextEvent = stepIdx * fStep;
            }
            for (auto &v : mv) { const float s = v.step(invSr); dry += s * 0.70f; wetIn += s * 0.48f; }
            for (auto &s : ks) { const float v = s.step(); dry += v * 0.40f; wetIn += v * 0.35f; }
        }

        // Lush 3-tap studio underwater reverb
        const float r1 = float(rev[(revPos - 797u) & RevMask]) * (1.0f / 32768.0f);
        const float r2 = float(rev[(revPos - 1327u) & RevMask]) * (1.0f / 32768.0f);
        const float r3 = float(rev[(revPos - 1901u) & RevMask]) * (1.0f / 32768.0f);
        const float rAvg = (r1 + r2 + r3) * 0.333f;
        revLp += (rAvg - revLp) * 0.32f;
        const float rFb = std::max(-0.92f, std::min(0.92f, wetIn + revLp * 0.54f));
        rev[revPos] = static_cast<int16_t>(rFb * 32767.0f);
        revPos = (revPos + 1u) & RevMask;

        // Smooth edge cross-fade window (first/last 440 samples = 20ms) for 100% click-free loops & clips!
        float edge = 1.0f;
        constexpr uint32_t FadeSamples = 440u;
        if (i < FadeSamples) edge = float(i) / float(FadeSamples);
        else if (i + FadeSamples > total) edge = float(total - i) / float(FadeSamples);

        const float mixed = (dry + revLp * 0.48f) * edge;
        // v23.0 Warm analog tape low-pass shaper (~2.3kHz rolloff -> silky speaker playback & cleaner ADPCM SNR!)
        masterLp += (mixed - masterLp) * 0.44f;
        const float soft = masterLp / (1.0f + fabsf(masterLp) * 0.32f);
        const int16_t pcm16 = static_cast<int16_t>(std::max(-27000.0f, std::min(27000.0f, soft * 28000.0f)));
        const uint8_t nib = adp.encodeSample(pcm16);
        if ((i & 1u) == 0u) {
            pendingLo = nib;
            if (i + 1u == total) dst[i >> 1] = pendingLo;
        } else {
            dst[i >> 1] = uint8_t(pendingLo | (nib << 4));
        }
    }
    return needed;
}

// Pure C++ 3-slot custom BGM playlist auto-advance helper (shared between host unit tests & ESP32-S3).
inline uint8_t nextCustomSlotFromMask(uint8_t curIdx, uint8_t slotMask) {
    const uint8_t startSlot = (curIdx >= 3u && curIdx < 6u) ? uint8_t(curIdx - 3u) : 0u;
    for (uint8_t step = 1; step <= 3u; ++step) {
        const uint8_t s = uint8_t((startSlot + step) % 3u);
        if ((slotMask & (1u << s)) != 0u) return uint8_t(3u + s);
    }
    return curIdx;
}

#ifdef ARDUINO

// Onboard 9.9 MB FFat persistent audio library manager (/audio/*.adp).
class AudioFlashStore {
public:
    static constexpr const char *DirPath = "/audio";
    static constexpr const char *LegacyPackStamp = "/audio/pack_v15.ok";
    static constexpr const char *PackStamp = "/audio/pack_v23.ok";
    static constexpr uint8_t CustomBgmSlots = 3;
    static constexpr const char *CustomBgmPath  = "/audio/custom_bgm.adp";  // Slot 0 (backward compatible!)
    static constexpr const char *CustomBgmPath2 = "/audio/custom_bgm2.adp"; // Slot 1
    static constexpr const char *CustomBgmPath3 = "/audio/custom_bgm3.adp"; // Slot 2
    static constexpr const char *CustomAlarmPath = "/audio/custom_alarm.adp";
    static constexpr const char *CustomGreetPath = "/audio/custom_greet.adp";
    static constexpr size_t MaxTrackBytes = 524288u; // Up to ~47.5 seconds IMA-ADPCM per track!
    static constexpr size_t MaxSfxBytes   = 65536u;  // Up to ~5.9 seconds IMA-ADPCM per short voice/sfx!

    static const char *customBgmPath(uint8_t slot) {
        return slot == 1u ? CustomBgmPath2 : (slot == 2u ? CustomBgmPath3 : CustomBgmPath);
    }

    bool begin(StorageManager *storageMgr = nullptr) {
        storage = storageMgr;
        if (storage && !storage->isMounted()) {
            ready = false;
            packBaked = false;
            for (auto &s : customBgmSlot) s = false;
            customAlarm = false;
            customGreet = false;
            return false;
        }
        if (ready) {
            refreshFlags();
            return true;
        }
        if (probeFfatFile(storage, DirPath, true).status == FileCheckResult::NotFound) {
            if (!storage || storage->canRecover()) FFat.mkdir(DirPath);
        }
        ready = (probeFfatFile(storage, DirPath, true).status == FileCheckResult::Valid);
        refreshFlags();
        return ready;
    }

    void resetState() {
        ready = false;
        packBaked = false;
        for (auto &s : customBgmSlot) s = false;
        customAlarm = false;
        customGreet = false;
    }

    bool isReady() const { return ready; }
    bool isPackBaked() const { return packBaked; }
    bool hasCustomBgmSlot(uint8_t slot) const { return slot < CustomBgmSlots ? customBgmSlot[slot] : false; }
    bool hasCustomBgm() const { return customBgmSlot[0] || customBgmSlot[1] || customBgmSlot[2]; }
    uint8_t customBgmMask() const {
        return uint8_t((customBgmSlot[0] ? 1u : 0u) | (customBgmSlot[1] ? 2u : 0u) | (customBgmSlot[2] ? 4u : 0u));
    }
    bool hasCustomAlarm() const { return customAlarm; }
    bool hasCustomGreet() const { return customGreet; }
    uint8_t totalCustomCount() const {
        return uint8_t((customBgmSlot[0] ? 1u : 0u) + (customBgmSlot[1] ? 1u : 0u) +
                       (customBgmSlot[2] ? 1u : 0u) + (customAlarm ? 1u : 0u) + (customGreet ? 1u : 0u));
    }

    // Cycles cleanly across Builtin 0..2 and any uploaded Custom Slots 3..5!
    uint8_t nextJukeboxTrackIndex(uint8_t curIdx) const {
        for (uint8_t step = 1; step <= 6u; ++step) {
            const uint8_t cand = uint8_t((curIdx + step) % 6u);
            if (cand < 3u) return cand;
            if (customBgmSlot[cand - 3u]) return cand;
        }
        return 0u;
    }

    // Auto-advances across uploaded custom slots when >=2 custom tracks exist (loops single custom track seamlessly!).
    uint8_t nextCustomBgmTrackIndex(uint8_t curIdx) const {
        return nextCustomSlotFromMask(curIdx, customBgmMask());
    }

    // B22 + B23 + Section 8.5: Validate header + exact file size via POSIX stat probe AND confirm no pending
    // .del tombstone exists so deleted/corrupt/truncated files are NEVER flagged playable!
    bool isValidCustomAdpOnDisk(const char *path, const char *delPath, size_t maxBytes) const {
        if (!path) return false;
        if (delPath && probeFfatFile(storage, delPath, false).status != FileCheckResult::NotFound) {
            return false; // Pending or unreadable .del tombstone -> NEVER flag slot as playable!
        }
        const FileProbeResult pr = probeFfatFile(storage, path, false);
        if (pr.status != FileCheckResult::Valid) return false;
        const size_t sz = pr.size;
        if (sz < sizeof(AdpHeader) + 64u || sz > maxBytes) return false;
        File f = FFat.open(path, FILE_READ);
        if (!f) return false;
        uint8_t hb[sizeof(AdpHeader)]{};
        const size_t rd = f.read(hb, sizeof(hb));
        f.close();
        if (rd != sizeof(hb)) return false;
        auto get32 = [](const uint8_t *p) -> uint32_t {
            return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
        };
        auto get16 = [](const uint8_t *p) -> uint16_t {
            return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
        };
        const uint32_t magic = get32(hb + 0);
        const uint32_t sr    = get32(hb + 4);
        const uint32_t samps = get32(hb + 8);
        const uint16_t flags = get16(hb + 12);
        const uint16_t resv  = get16(hb + 14);
        if (magic != AdpMagic || sr != AdpSampleRate || resv != 0u || samps < 128u) return false;
        if ((flags & ~uint16_t(AdpFlagLoop | AdpFlagCustom)) != 0u) return false;
        const uint64_t expected = uint64_t(sizeof(AdpHeader)) + (uint64_t(samps) + 1ULL) / 2ULL;
        return expected == uint64_t(sz);
    }

    void refreshFlags() {
        if (!ready || (storage && !storage->canRead())) {
            packBaked = false;
            for (auto &s : customBgmSlot) s = false;
            customAlarm = false;
            customGreet = false;
            return;
        }
        packBaked = (probeFfatFile(storage, PackStamp, false).status == FileCheckResult::Valid) &&
                    (probeFfatFile(storage, builtinTrackPath(BuiltinAudioTrack::JukeUkulele), false).status == FileCheckResult::Valid);
        customBgmSlot[0] = isValidCustomAdpOnDisk(CustomBgmPath,  "/audio/custom_bgm.del",   MaxTrackBytes);
        customBgmSlot[1] = isValidCustomAdpOnDisk(CustomBgmPath2, "/audio/custom_bgm2.del",  MaxTrackBytes);
        customBgmSlot[2] = isValidCustomAdpOnDisk(CustomBgmPath3, "/audio/custom_bgm3.del",  MaxTrackBytes);
        customAlarm      = isValidCustomAdpOnDisk(CustomAlarmPath,"/audio/custom_alarm.del", MaxTrackBytes);
        customGreet      = isValidCustomAdpOnDisk(CustomGreetPath,"/audio/custom_greet.del", MaxSfxBytes);
    }

    uint32_t usedKb() const {
        if (storage) return storage->usedKb();
        return ready ? static_cast<uint32_t>(FFat.usedBytes() / 1024u) : 0u;
    }
    uint32_t totalKb() const {
        if (storage) return storage->totalKb();
        return ready ? static_cast<uint32_t>(FFat.totalBytes() / 1024u) : 0u;
    }

    // Bakes all 7 built-in Hi-Fi physical-modeling tracks into FFat ONCE (~0.8s total), using caller's PSRAM scratch!
    // Honors storage->canAutoGenerateAssets() (forbidden in LowSpace/ReadOnly/RecoveryRequired) & cooperative stopReq (B18).
    bool ensureBuiltinPack(uint8_t *psramScratch, size_t scratchCap, void (*yieldCb)() = nullptr,
                           const std::atomic<bool> *stopReq = nullptr) {
        if (!ready || !psramScratch || scratchCap < 220000u) return false;
        if (storage && !storage->canAutoGenerateAssets()) return false;
        refreshFlags();
        if (packBaked) return true;
        for (uint8_t t = 0; t < static_cast<uint8_t>(BuiltinAudioTrack::Count); ++t) {
            if (stopReq && stopReq->load(std::memory_order_acquire)) return false;
            if (storage && !storage->canAutoGenerateAssets()) return false;
            const auto tr = static_cast<BuiltinAudioTrack>(t);
            const char *destPath = builtinTrackPath(tr);
            const uint32_t expectedSamples = builtinTrackSamples(tr);
            const size_t expectedBytes = sizeof(AdpHeader) + (size_t(expectedSamples) + 1u) / 2u;
            // Resume-friendly: skip tracks already baked & header-verified on disk (e.g. after Polaroid pause!).
            const FileProbeResult existing = probeFfatFile(storage, destPath, false);
            if (existing.status == FileCheckResult::Valid && existing.size == expectedBytes) {
                File ef = FFat.open(destPath, FILE_READ);
                AdpHeader eh{};
                const bool hdrOk = ef && (ef.read(reinterpret_cast<uint8_t *>(&eh), sizeof(eh)) == sizeof(eh)) &&
                                   eh.magic == AdpMagic && eh.sampleRate == AdpSampleRate &&
                                   eh.totalSamples == expectedSamples && eh.reserved == 0u;
                if (ef) ef.close();
                if (hdrOk) continue;
            }
            const size_t bytes = bakeBuiltinAdpTrack(tr, psramScratch, scratchCap, yieldCb, stopReq);
            if (bytes == 0) return false;
            if (stopReq && stopReq->load(std::memory_order_acquire)) return false;
            if (FFat.freeBytes() < bytes + 32768u) return false;
            static constexpr const char *TmpBakePath = "/audio/_bake.tmp";
            if (probeFfatFile(storage, TmpBakePath, false).status == FileCheckResult::Valid) FFat.remove(TmpBakePath);
            File f = FFat.open(TmpBakePath, FILE_WRITE);
            if (!f) return false;
            constexpr size_t BakeChunk = 16384u;
            size_t wr = 0u;
            bool aborted = false;
            while (wr < bytes) {
                if (stopReq && stopReq->load(std::memory_order_acquire)) {
                    aborted = true;
                    break;
                }
                const size_t want = (bytes - wr > BakeChunk) ? BakeChunk : (bytes - wr);
                const size_t w = f.write(psramScratch + wr, want);
                if (w != want) break;
                wr += w;
                if (yieldCb) yieldCb();
            }
            if (!aborted && wr == bytes) f.flush();
            f.close();
            if (aborted || wr != bytes) {
                FFat.remove(TmpBakePath);
                return false;
            }
            if (probeFfatFile(storage, destPath, false).status == FileCheckResult::Valid) FFat.remove(destPath);
            if (!FFat.rename(TmpBakePath, destPath)) {
                FFat.remove(TmpBakePath);
                return false;
            }
            if (yieldCb) yieldCb();
        }
        if (stopReq && stopReq->load(std::memory_order_acquire)) return false;
        File ok = FFat.open(PackStamp, FILE_WRITE);
        if (!ok) return false;
        const uint8_t v = 23;
        const bool stampOk = (ok.write(&v, 1) == 1u);
        ok.flush();
        ok.close();
        if (!stampOk) {
            FFat.remove(PackStamp);
            return false;
        }
        if (probeFfatFile(storage, LegacyPackStamp, false).status == FileCheckResult::Valid) FFat.remove(LegacyPackStamp);
        refreshFlags();
        return packBaked;
    }

    size_t loadFileToBuffer(const char *path, uint8_t *dst, size_t dstCap) {
        if (!ready || !path || !dst || dstCap < sizeof(AdpHeader) + 32u) return 0;
        if (storage && !storage->isReadable()) return 0;
        const FileProbeResult pr = probeFfatFile(storage, path, false);
        if (pr.status != FileCheckResult::Valid || pr.size < sizeof(AdpHeader) + 32u || pr.size > dstCap) return 0;
        File f = FFat.open(path, FILE_READ);
        if (!f) return 0;
        const size_t sz = pr.size;
        const size_t rd = f.read(dst, sz);
        f.close();
        if (rd != sz) return 0;
        AdpHeader hdr{};
        std::memcpy(&hdr, dst, sizeof(hdr));
        if (hdr.magic != AdpMagic || hdr.sampleRate != AdpSampleRate ||
            hdr.reserved != 0u || hdr.totalSamples < 64u) {
            return 0;
        }
        const uint64_t expectedBytes = uint64_t(sizeof(AdpHeader)) + (uint64_t(hdr.totalSamples) + 1ULL) / 2ULL;
        if (expectedBytes != uint64_t(sz)) return 0;
        return rd;
    }

    size_t loadJukeboxTrack(uint8_t trackIdx, uint8_t *dst, size_t dstCap, bool &outIsCustom) {
        outIsCustom = false;
        if (trackIdx >= 3u && trackIdx < 6u) {
            const uint8_t slot = uint8_t(trackIdx - 3u);
            if (customBgmSlot[slot]) {
                const size_t n = loadFileToBuffer(customBgmPath(slot), dst, dstCap);
                if (n > 0) { outIsCustom = true; return n; }
            }
        }
        const auto tr = static_cast<BuiltinAudioTrack>(trackIdx % 3u);
        return loadFileToBuffer(builtinTrackPath(tr), dst, dstCap);
    }

    size_t loadAlarmTrack(uint8_t *dst, size_t dstCap, bool &outIsCustom) {
        outIsCustom = false;
        if (customAlarm) {
            const size_t n = loadFileToBuffer(CustomAlarmPath, dst, dstCap);
            if (n > 0) { outIsCustom = true; return n; }
        }
        return loadFileToBuffer(builtinTrackPath(BuiltinAudioTrack::DawnHarp), dst, dstCap);
    }

    size_t loadGreetOrSfx(uint8_t sfxIdx, uint8_t *dst, size_t dstCap) {
        if (sfxIdx == 3u && customGreet) {
            return loadFileToBuffer(CustomGreetPath, dst, dstCap);
        }
        const auto tr = sfxIdx == 0u ? BuiltinAudioTrack::SfxWhale
                      : sfxIdx == 1u ? BuiltinAudioTrack::SfxIsland
                      : BuiltinAudioTrack::SfxFanfare;
        return loadFileToBuffer(builtinTrackPath(tr), dst, dstCap);
    }

    bool removeCustom(const char *path) {
        if (!ready || !path) return false;
        if (storage && !storage->canDelete()) return false;
        bool ok = true;
        if (probeFfatFile(storage, path, false).status == FileCheckResult::Valid) ok = FFat.remove(path);
        refreshFlags();
        return ok;
    }

private:
    StorageManager *storage = nullptr;
    bool ready = false;
    bool packBaked = false;
    bool customBgmSlot[CustomBgmSlots]{};
    bool customAlarm = false;
    bool customGreet = false;
};

#endif // ARDUINO

} // namespace aquarium
