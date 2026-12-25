#pragma once
// F1-Lite ROM-Deflate Asset Inflater (+0 B decoder Flash on ESP32-S3 via Mask ROM tinfl_decompress!).
// NOTE: Included inside `namespace aquarium` (from src/scene_world.hpp), so all symbols below live
// directly in `namespace aquarium` without double-nesting.

#ifdef ARDUINO
extern "C" {
// ESP32-S3 Mask ROM symbol at 0x40000828 (esp32s3.rom.ld).
// Calling tinfl_decompress() with a PSRAM-allocated state buffer avoids putting the ~11 KB
// tinfl_decompressor struct on loopTask's 8 KB stack (unlike tinfl_decompress_mem_to_mem)!
int tinfl_decompress(void *r, const uint8_t *pIn_buf_next, size_t *pIn_buf_size,
                     uint8_t *pOut_buf_start, uint8_t *pOut_buf_next, size_t *pOut_buf_size,
                     uint32_t decomp_flags);
}
#endif

namespace asset_inflate_detail {

#ifndef ARDUINO
// Compact, self-contained, ASan/UBSan-clean RFC-1951 raw-deflate inflater for host simulator & tests
// (zero external -lz dependency!).
struct HuffTree {
    uint16_t count[16]{};
    uint16_t sym[288]{};
    int maxLen = 0;

    bool build(const uint8_t *lengths, int numSyms) {
        for (int i = 0; i < 16; ++i) count[i] = 0;
        maxLen = 0;
        for (int i = 0; i < numSyms; ++i) {
            const uint8_t l = lengths[i];
            if (l > 15u) return false;
            if (l > 0u) {
                ++count[l];
                if (int(l) > maxLen) maxLen = int(l);
            }
        }
        uint16_t offs[16]{};
        uint16_t total = 0;
        for (int l = 1; l <= 15; ++l) {
            offs[l] = total;
            total = static_cast<uint16_t>(total + count[l]);
        }
        if (total > 288u) return false;
        for (int i = 0; i < numSyms; ++i) {
            const uint8_t l = lengths[i];
            if (l > 0u) {
                sym[offs[l]++] = static_cast<uint16_t>(i);
            }
        }
        return true;
    }
};

struct BitReader {
    const uint8_t *src = nullptr;
    size_t len = 0;
    size_t pos = 0;
    uint32_t buf = 0;
    int bits = 0;

    inline bool ensure(int n) {
        while (bits < n) {
            if (pos >= len) return false;
            buf |= uint32_t(src[pos++]) << bits;
            bits += 8;
        }
        return true;
    }

    inline bool readBits(int n, uint32_t &out) {
        if (n == 0) { out = 0; return true; }
        if (!ensure(n)) return false;
        out = buf & ((1u << n) - 1u);
        buf >>= n;
        bits -= n;
        return true;
    }

    inline void alignByte() {
        const int drop = bits & 7;
        buf >>= drop;
        bits -= drop;
    }

    inline bool readAlignedBytes(uint8_t *dst, size_t n) {
        alignByte();
        while (bits >= 8 && n > 0) {
            *dst++ = static_cast<uint8_t>(buf & 0xFFu);
            buf >>= 8;
            bits -= 8;
            --n;
        }
        if (pos + n > len) return false;
        if (n > 0) {
            std::memcpy(dst, src + pos, n);
            pos += n;
        }
        return true;
    }

    inline int decodeSym(const HuffTree &t) {
        int code = 0;
        int first = 0;
        int index = 0;
        for (int l = 1; l <= t.maxLen; ++l) {
            uint32_t bit = 0;
            if (!readBits(1, bit)) return -1;
            code = (code << 1) | int(bit);
            const int cnt = int(t.count[l]);
            if (code - cnt < first) {
                return int(t.sym[index + (code - first)]);
            }
            index += cnt;
            first = (first + cnt) << 1;
        }
        return -1;
    }
};

static inline bool hostInflateRaw(const uint8_t *src, size_t srcLen, uint8_t *dst, size_t dstLen) {
    static constexpr uint16_t kLenBase[29] = {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
    };
    static constexpr uint8_t kLenExtra[29] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
    };
    static constexpr uint16_t kDistBase[30] = {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
    };
    static constexpr uint8_t kDistExtra[30] = {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
    };
    static constexpr uint8_t kClOrder[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
    };

    BitReader br{src, srcLen, 0, 0, 0};
    size_t outPos = 0;
    uint32_t bfinal = 0;

    do {
        uint32_t btype = 0;
        if (!br.readBits(1, bfinal) || !br.readBits(2, btype)) return false;
        if (btype == 0u) {
            uint8_t hdr[4]{};
            if (!br.readAlignedBytes(hdr, 4)) return false;
            const uint16_t len = uint16_t(hdr[0]) | (uint16_t(hdr[1]) << 8);
            const uint16_t nlen = uint16_t(hdr[2]) | (uint16_t(hdr[3]) << 8);
            if (len != uint16_t(~nlen)) return false;
            if (outPos + len > dstLen) return false;
            if (!br.readAlignedBytes(dst + outPos, len)) return false;
            outPos += len;
        } else if (btype == 1u || btype == 2u) {
            HuffTree litTree{}, distTree{};
            if (btype == 1u) {
                uint8_t ll[288];
                for (int i = 0; i <= 143; ++i) ll[i] = 8;
                for (int i = 144; i <= 255; ++i) ll[i] = 9;
                for (int i = 256; i <= 279; ++i) ll[i] = 7;
                for (int i = 280; i <= 287; ++i) ll[i] = 8;
                uint8_t dl[32];
                for (int i = 0; i < 32; ++i) dl[i] = 5;
                if (!litTree.build(ll, 288) || !distTree.build(dl, 32)) return false;
            } else {
                uint32_t hlitR = 0, hdistR = 0, hclenR = 0;
                if (!br.readBits(5, hlitR) || !br.readBits(5, hdistR) || !br.readBits(4, hclenR)) return false;
                const int hlit = int(hlitR) + 257;
                const int hdist = int(hdistR) + 1;
                const int hclen = int(hclenR) + 4;
                if (hlit > 286 || hdist > 30) return false;

                uint8_t clLens[19]{};
                for (int i = 0; i < hclen; ++i) {
                    uint32_t v = 0;
                    if (!br.readBits(3, v)) return false;
                    clLens[kClOrder[i]] = static_cast<uint8_t>(v);
                }
                HuffTree clTree{};
                if (!clTree.build(clLens, 19)) return false;

                uint8_t allLens[320]{};
                int idx = 0;
                const int total = hlit + hdist;
                while (idx < total) {
                    const int s = br.decodeSym(clTree);
                    if (s < 0) return false;
                    if (s < 16) {
                        allLens[idx++] = static_cast<uint8_t>(s);
                    } else if (s == 16) {
                        if (idx == 0) return false;
                        uint32_t rep = 0;
                        if (!br.readBits(2, rep)) return false;
                        const int cnt = 3 + int(rep);
                        if (idx + cnt > total) return false;
                        const uint8_t prev = allLens[idx - 1];
                        for (int k = 0; k < cnt; ++k) allLens[idx++] = prev;
                    } else if (s == 17 || s == 18) {
                        uint32_t rep = 0;
                        if (!br.readBits(s == 17 ? 3 : 7, rep)) return false;
                        const int cnt = (s == 17 ? 3 : 11) + int(rep);
                        if (idx + cnt > total) return false;
                        for (int k = 0; k < cnt; ++k) allLens[idx++] = 0;
                    } else {
                        return false;
                    }
                }
                if (!litTree.build(allLens, hlit) || !distTree.build(allLens + hlit, hdist)) return false;
            }

            for (;;) {
                const int sym = br.decodeSym(litTree);
                if (sym < 0) return false;
                if (sym < 256) {
                    if (outPos >= dstLen) return false;
                    dst[outPos++] = static_cast<uint8_t>(sym);
                } else if (sym == 256) {
                    break;
                } else {
                    const int li = sym - 257;
                    if (li < 0 || li >= 29) return false;
                    uint32_t lExt = 0;
                    if (!br.readBits(kLenExtra[li], lExt)) return false;
                    const size_t matchLen = size_t(kLenBase[li]) + size_t(lExt);

                    const int dsym = br.decodeSym(distTree);
                    if (dsym < 0 || dsym >= 30) return false;
                    uint32_t dExt = 0;
                    if (!br.readBits(kDistExtra[dsym], dExt)) return false;
                    const size_t dist = size_t(kDistBase[dsym]) + size_t(dExt);
                    if (dist == 0 || dist > outPos || outPos + matchLen > dstLen) return false;
                    for (size_t k = 0; k < matchLen; ++k) {
                        dst[outPos] = dst[outPos - dist];
                        ++outPos;
                    }
                }
            }
        } else {
            return false;
        }
    } while (!bfinal);

    return outPos == dstLen;
}
#endif // !ARDUINO

} // namespace asset_inflate_detail

static inline bool inflateRawDeflate(const uint8_t *src, size_t srcLen, void *dst, size_t dstLen) {
    if (!src || !srcLen || !dst || !dstLen) return false;
#ifdef ARDUINO
    // Keep the ~11 KB tinfl_decompressor state in PSRAM (zero stack, zero internal DRAM!)
    constexpr size_t StateBytes = 12288u;
    void *state = heap_caps_malloc(StateBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!state) state = calloc(1, StateBytes);
    if (!state) return false;
    std::memset(state, 0, StateBytes); // m_state = 0 (tinfl_init)
    size_t inSz = srcLen;
    size_t outSz = dstLen;
    uint8_t *outPtr = static_cast<uint8_t *>(dst);
    // Flag 4 = TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF (raw deflate, no zlib header)
    const int st = tinfl_decompress(state, src, &inSz, outPtr, outPtr, &outSz, 4u);
    heap_caps_free(state);
    return (st == 0) && (outSz == dstLen);
#else
    return asset_inflate_detail::hostInflateRaw(src, srcLen, static_cast<uint8_t *>(dst), dstLen);
#endif
}

static inline void decodeBackgroundSprite(uint16_t *dst320x240) {
    if (!dst320x240) return;
    if (!inflateRawDeflate(background_sprite::zdata, background_sprite::zsize,
                           dst320x240, background_sprite::RawBytes)) {
        std::memset(dst320x240, 0, background_sprite::RawBytes);
    }
}

static inline const uint32_t *getWonderPixels(unsigned wonderIdx) {
    if (wonderIdx >= wonder_sprites::Count) return nullptr;
    const auto &sp = wonder_sprites::sprites[wonderIdx];
    if (sp.pixels) return sp.pixels;
    const size_t needBytes = size_t(sp.width) * size_t(sp.height) * sizeof(uint32_t);
    if (needBytes == 0 || !sp.zdata || !sp.zsize) return nullptr;

    // Dedicated tiny cache slot for Bottle (1.4 KB) so Treasure Chest / Scenery icons never evict
    // an active big Wonder (Whale/Humpback/Manta/Mermaid/Submarine) in the 64 KB main slot!
    if (wonderIdx == wonder_sprites::IdBottle) {
        static uint32_t *sBottleBuf = nullptr;
        static bool sBottleReady = false;
        if (sBottleReady && sBottleBuf) return sBottleBuf;
        if (!sBottleBuf) {
#ifdef ARDUINO
            sBottleBuf = static_cast<uint32_t *>(heap_caps_malloc(needBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
            if (!sBottleBuf) sBottleBuf = static_cast<uint32_t *>(malloc(needBytes));
#else
            static uint32_t hostBottle[15 * 24];
            sBottleBuf = hostBottle;
#endif
        }
        if (!sBottleBuf) return nullptr;
        if (inflateRawDeflate(sp.zdata, sp.zsize, sBottleBuf, needBytes)) {
            sBottleReady = true;
            return sBottleBuf;
        }
        return nullptr;
    }

    // Single reusable PSRAM buffer (~62 KB) for active big wonder (zero per-frame decode, zero leak!)
    static uint32_t *sMainBuf = nullptr;
    static int sLoadedIdx = -1;
    if (sLoadedIdx == int(wonderIdx) && sMainBuf) return sMainBuf;
    if (!sMainBuf) {
#ifdef ARDUINO
        constexpr size_t CapBytes = wonder_sprites::MaxWonderRawBytes;
        sMainBuf = static_cast<uint32_t *>(heap_caps_malloc(CapBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!sMainBuf) sMainBuf = static_cast<uint32_t *>(malloc(CapBytes));
#else
        static uint32_t hostWonder[wonder_sprites::MaxWonderRawBytes / sizeof(uint32_t)];
        sMainBuf = hostWonder;
#endif
    }
    if (!sMainBuf || needBytes > wonder_sprites::MaxWonderRawBytes) return nullptr;
    if (inflateRawDeflate(sp.zdata, sp.zsize, sMainBuf, needBytes)) {
        sLoadedIdx = int(wonderIdx);
        return sMainBuf;
    }
    sLoadedIdx = -1;
    return nullptr;
}

static inline const uint32_t *getWonderPixels(const wonder_sprites::WonderSprite &sp) {
    return sp.pixels ? sp.pixels : getWonderPixels(unsigned(sp.id));
}
