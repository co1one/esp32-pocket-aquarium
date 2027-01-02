#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cstdio>
#ifdef ARDUINO
#include <FFat.h>
#endif

namespace aquarium {

// Single source of truth for firmware version across Diagnostics, Phone Studio & Serial telemetry.
constexpr const char FirmwareVersion[] = "V43.9.4";

constexpr int PolaroidGalleryCap = 12;

struct PolaroidMeta {
    uint16_t year = 0;
    uint8_t month = 0;
    uint8_t day = 0;
    uint16_t shotNum = 0;
    uint8_t valid = 0;
    uint8_t pad = 0;
};

struct PolaroidAlbumView {
    const uint16_t *pixels = nullptr; // 320x240 RGB565 snapshot (newest-first index)
    PolaroidMeta meta{};
    uint8_t index = 0;                // 0-based current photo index
    uint8_t count = 0;                // total stored photos (0..12)
    bool confirmDelete = false;       // 2-tap delete confirmation active
    bool slideshow = false;           // Desk Polaroid Slideshow Mode (auto-advances every 15s!)
    int clockMinutes = -1;            // Live RTC minutes-of-day for subtle slideshow mini clock
    bool toastActive = false;         // Active PolaroidTxNotice banner (e.g., DeletedOk / DeleteFailed)
    uint8_t toastNotice = 0;          // Cast from Scene::PolaroidTxNotice
};

struct HardwareDiagView {
    float fps = 0.0f;
    uint16_t renderMs = 0;
    uint16_t spiMs = 0;
    uint32_t freeHeapKb = 0;
    uint32_t freePsramKb = 0;
    uint8_t albumCount = 0;
    bool ffatReady = false;
    float vbat = 0.0f;
    int8_t batPct = -1;
    bool usbPowered = true;
    bool ecoMode = false;
    uint16_t estMinutes = 0;
    float tiltX = 0.0f, tiltY = 0.0f;
    bool touchOk = true;
    char wifiSsid[40]{};
    // v11.0 Rolling live FPS sparkline history (28 samples, stored as uint8_t(fps * 2) for 0.5 FPS resolution!)
    static constexpr int FpsHistCap = 28;
    uint8_t fpsHist[FpsHistCap]{};
    uint8_t fpsHistCount = 0;
    uint8_t fpsHistHead = 0;
    // v15.0 Onboard FFat storage & audio pack telemetry
    uint16_t ffatUsedKb = 0;
    uint16_t ffatTotalKb = 0;
    bool audioPackReady = false;
    uint8_t customAudioCount = 0;
    uint16_t cpuMhz = 240;
    // v43.2 On-screen live micro-profiler breakdown (in 0.1ms tenths, zero steady-state overhead!)
    uint16_t stepTenthsMs = 0;
    uint16_t seabedTenthsMs = 0;
    uint16_t fishTenthsMs = 0;
    // v43.9.1 Reliability & Data Integrity diagnostics
    char storageStateCode[12]{};
    char galleryStateCode[12]{};
    uint8_t corruptPhotos = 0;
    uint8_t indeterminateTx = 0;
    char wakePolicyCode[6]{};
    uint32_t nvsFailCount = 0;
};

#ifdef ARDUINO

// Persistent 12-photo Polaroid album backed by ESP32-S3 onboard 9.9 MB FFat flash partition!
class PolaroidFlashStore {
public:
    static constexpr uint32_t LegacyMagic6 = 0x504F4C37u; // "POL7" (v7.0..v9.0 6-slot format)
    static constexpr uint32_t Magic = 0x504F4C3Au;        // "POL:" (v10.0 12-slot format)
    static constexpr size_t FrameBytes = 320u * 240u * sizeof(uint16_t);

    struct LegacyHeader6 {
        uint32_t magic = LegacyMagic6;
        uint8_t count = 0;
        uint8_t head = 0;
        uint16_t totalShots = 0;
        PolaroidMeta slots[6]{};
    };

    struct MetaHeader {
        uint32_t magic = Magic;
        uint8_t count = 0;
        uint8_t head = 0;
        uint16_t totalShots = 0;
        PolaroidMeta slots[PolaroidGalleryCap]{};
    };

    bool begin() {
        if (ready) return true;
        // v43.9 (B01): NEVER auto-format FFat on mount failure!
        if (!FFat.begin(false, "/ffat", 6)) return false;
        if (!FFat.exists("/polaroids") && !FFat.mkdir("/polaroids")) return false;
        ready = true;
        return true;
    }

    bool isReady() const { return ready; }

    // v43.3 Fast boot metadata-only index load (<5ms vs ~1.2s reading 12 full 153KB frames!):
    // Populates chronological `metas[0..outCount-1]` and maps each slot to its disk file `diskSlotMap[k]`.
    bool loadMetaIndex(PolaroidMeta metas[PolaroidGalleryCap], uint8_t diskSlotMap[PolaroidGalleryCap],
                       uint8_t &outCount, uint8_t &outHead, uint16_t &outTotalShots) {
        outCount = 0;
        outHead = 0;
        outTotalShots = 0;
        for (int i = 0; i < PolaroidGalleryCap; ++i) { metas[i] = {}; diskSlotMap[i] = uint8_t(i); }
        if (!ready) return false;
        File mf = FFat.open("/polaroids/meta.bin", FILE_READ);
        if (!mf) return false;
        MetaHeader hdr{};
        const size_t n = mf.read(reinterpret_cast<uint8_t *>(&hdr), sizeof(hdr));
        mf.close();
        int cap = PolaroidGalleryCap;
        if (n == sizeof(LegacyHeader6) && hdr.magic == LegacyMagic6 && hdr.count <= 6 && hdr.head < 6) {
            cap = 6;
        } else if (n != sizeof(hdr) || hdr.magic != Magic || hdr.count > PolaroidGalleryCap ||
                   hdr.head >= PolaroidGalleryCap) {
            return false;
        }
        // Fast-path for modern 12-slot ring buffer: preserve exact physical slot indices (slot == disk s{slot}.raw)
        // whenever all ring entries exist on disk so future wrap-around saves NEVER overwrite a newer photo or shift metadata!
        if (cap == PolaroidGalleryCap && hdr.magic == Magic && hdr.count > 0) {
            bool allRingOk = true;
            for (int k = 0; k < hdr.count; ++k) {
                const int slot = (int(hdr.head) + cap - int(hdr.count) + k) % cap;
                char path[32];
                std::snprintf(path, sizeof(path), "/polaroids/s%d.raw", slot);
                if (!hdr.slots[slot].valid || !FFat.exists(path)) {
                    allRingOk = false;
                    break;
                }
            }
            if (allRingOk) {
                for (int k = 0; k < hdr.count; ++k) {
                    const int slot = (int(hdr.head) + cap - int(hdr.count) + k) % cap;
                    metas[slot] = hdr.slots[slot];
                    diskSlotMap[slot] = uint8_t(slot);
                }
                outCount = hdr.count;
                outHead = hdr.head;
                outTotalShots = hdr.totalShots;
                return true;
            }
        }
        // Fallback compaction for LegacyHeader6 migration or missing-file recovery (savePolaroidSnapshot normalizes via rewriteAll).
        uint8_t loaded = 0;
        for (int k = 0; k < hdr.count; ++k) {
            const int oldest = (int(hdr.head) + cap - int(hdr.count) + k) % cap;
            if (!hdr.slots[oldest].valid) continue;
            char path[32];
            std::snprintf(path, sizeof(path), "/polaroids/s%d.raw", oldest);
            if (!FFat.exists(path)) continue;
            metas[loaded] = hdr.slots[oldest];
            diskSlotMap[loaded] = uint8_t(oldest);
            ++loaded;
        }
        outCount = loaded;
        outHead = uint8_t(loaded % PolaroidGalleryCap);
        outTotalShots = hdr.totalShots;
        return loaded > 0;
    }

    // Loads a single 153KB Polaroid frame in yield-friendly 16KB chunks so Core 0 audio & LCD never stutter!
    bool loadSingleSlot(uint8_t diskIdx, uint16_t *dst) {
        if (!ready || !dst || diskIdx >= PolaroidGalleryCap) return false;
        char path[32];
        std::snprintf(path, sizeof(path), "/polaroids/s%u.raw", unsigned(diskIdx));
        File pf = FFat.open(path, FILE_READ);
        if (!pf) return false;
        uint8_t *out = reinterpret_cast<uint8_t *>(dst);
        size_t got = 0;
        constexpr size_t Chunk = 16384u;
        while (got < FrameBytes) {
            const size_t want = (FrameBytes - got > Chunk) ? Chunk : (FrameBytes - got);
            const size_t r = pf.read(out + got, want);
            if (r == 0u) break;
            got += r;
            delay(1);
        }
        pf.close();
        return got == FrameBytes;
    }

    bool loadAll(uint16_t *buffers[PolaroidGalleryCap], PolaroidMeta metas[PolaroidGalleryCap],
                 uint8_t &outCount, uint8_t &outHead, uint16_t &outTotalShots) {
        outCount = 0;
        outHead = 0;
        outTotalShots = 0;
        for (int i = 0; i < PolaroidGalleryCap; ++i) metas[i] = {};
        if (!ready) return false;
        File mf = FFat.open("/polaroids/meta.bin", FILE_READ);
        if (!mf) return false;
        MetaHeader hdr{};
        const size_t n = mf.read(reinterpret_cast<uint8_t *>(&hdr), sizeof(hdr));
        mf.close();
        int cap = PolaroidGalleryCap;
        if (n == sizeof(LegacyHeader6) && hdr.magic == LegacyMagic6 && hdr.count <= 6 && hdr.head < 6) {
            cap = 6;
        } else if (n != sizeof(hdr) || hdr.magic != Magic || hdr.count > PolaroidGalleryCap ||
                   hdr.head >= PolaroidGalleryCap) {
            return false;
        }
        // Compact valid photos cleanly in chronological order so there are never empty holes!
        uint8_t loaded = 0;
        for (int k = 0; k < hdr.count; ++k) {
            const int oldest = (int(hdr.head) + cap - int(hdr.count) + k) % cap;
            if (!hdr.slots[oldest].valid || !buffers[loaded]) continue;
            char path[32];
            std::snprintf(path, sizeof(path), "/polaroids/s%d.raw", oldest);
            File pf = FFat.open(path, FILE_READ);
            if (!pf) continue;
            const size_t rd = pf.read(reinterpret_cast<uint8_t *>(buffers[loaded]), FrameBytes);
            pf.close();
            if (rd == FrameBytes) {
                metas[loaded] = hdr.slots[oldest];
                ++loaded;
            }
        }
        outCount = loaded;
        outHead = uint8_t(loaded % PolaroidGalleryCap);
        outTotalShots = hdr.totalShots;
        return loaded > 0;
    }

    bool saveSlot(uint8_t physIdx, const uint16_t *frame, const PolaroidMeta metas[PolaroidGalleryCap],
                  uint8_t count, uint8_t head, uint16_t totalShots) {
        if (!ready || !frame || physIdx >= PolaroidGalleryCap) return false;
        char path[32];
        std::snprintf(path, sizeof(path), "/polaroids/s%u.raw", unsigned(physIdx));
        File pf = FFat.open(path, FILE_WRITE);
        if (!pf) return false;
        const size_t wr = pf.write(reinterpret_cast<const uint8_t *>(frame), FrameBytes);
        pf.close();
        if (wr != FrameBytes) return false;
        return writeMeta(metas, count, head, totalShots);
    }

    bool rewriteAll(uint16_t *buffers[PolaroidGalleryCap], const PolaroidMeta metas[PolaroidGalleryCap],
                    uint8_t count, uint8_t head, uint16_t totalShots) {
        if (!ready) return false;
        for (int i = 0; i < PolaroidGalleryCap; ++i) {
            char path[32];
            std::snprintf(path, sizeof(path), "/polaroids/s%d.raw", i);
            if (metas[i].valid && buffers[i]) {
                File pf = FFat.open(path, FILE_WRITE);
                if (pf) {
                    pf.write(reinterpret_cast<const uint8_t *>(buffers[i]), FrameBytes);
                    pf.close();
                }
            } else if (FFat.exists(path)) {
                FFat.remove(path);
            }
        }
        return writeMeta(metas, count, head, totalShots);
    }

    void clearAll() {
        if (!ready) return;
        for (int i = 0; i < PolaroidGalleryCap; ++i) {
            char path[32];
            std::snprintf(path, sizeof(path), "/polaroids/s%d.raw", i);
            if (FFat.exists(path)) FFat.remove(path);
        }
        if (FFat.exists("/polaroids/meta.bin")) FFat.remove("/polaroids/meta.bin");
    }

private:
    bool writeMeta(const PolaroidMeta metas[PolaroidGalleryCap], uint8_t count, uint8_t head, uint16_t totalShots) {
        MetaHeader hdr{};
        hdr.magic = Magic;
        hdr.count = count;
        hdr.head = head;
        hdr.totalShots = totalShots;
        for (int i = 0; i < PolaroidGalleryCap; ++i) hdr.slots[i] = metas[i];
        File mf = FFat.open("/polaroids/meta.bin", FILE_WRITE);
        if (!mf) return false;
        const size_t wr = mf.write(reinterpret_cast<const uint8_t *>(&hdr), sizeof(hdr));
        mf.close();
        return wr == sizeof(hdr);
    }

    bool ready = false;
};
#endif // ARDUINO

} // namespace aquarium
