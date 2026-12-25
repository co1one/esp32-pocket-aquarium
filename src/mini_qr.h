#pragma once
#include <cstdint>
#include <cstring>
#include <cstdlib>

namespace aquarium {

// Zero-dependency ISO/IEC 18004 QR Code encoder (Versions 1..3, Byte mode, ECC Level L, up to 53 bytes).
// Renders crisp scannable QR codes directly onto the 320x240 LCD for Phone Studio & Wi-Fi Portal!
class MiniQr {
public:
    static constexpr int MaxSize = 29; // Version 3 = 29x29

    bool encode(const char *text) {
        if (!text) return false;
        const size_t len = std::strlen(text);
        if (len == 0 || len > 53) return false;

        if (len <= 17) {
            ver = 1; sz = 21; dataCw = 19; ecCw = 7; alignPos = 0;
        } else if (len <= 32) {
            ver = 2; sz = 25; dataCw = 34; ecCw = 10; alignPos = 18;
        } else {
            ver = 3; sz = 29; dataCw = 55; ecCw = 15; alignPos = 22;
        }

        // 1. Pack Byte-mode bitstream: mode(0100) + len(8b) + payload + terminator(<=4b) + pad bytes(EC/11).
        uint8_t cw[70]{};
        int bitPos = 0;
        auto pushBits = [&](uint32_t val, int count) {
            for (int i = count - 1; i >= 0; --i) {
                if ((val >> i) & 1u) cw[bitPos >> 3] |= uint8_t(1u << (7 - (bitPos & 7)));
                ++bitPos;
            }
        };
        pushBits(0x4u, 4);
        pushBits(uint32_t(len), 8);
        for (size_t i = 0; i < len; ++i) pushBits(uint8_t(text[i]), 8);
        const int capBits = dataCw * 8;
        const int termBits = (capBits - bitPos) < 4 ? (capBits - bitPos) : 4;
        pushBits(0u, termBits);
        if (bitPos & 7) pushBits(0u, 8 - (bitPos & 7));
        int byteIdx = bitPos >> 3;
        bool alt = false;
        while (byteIdx < dataCw) {
            cw[byteIdx++] = alt ? 0x11u : 0xECu;
            alt = !alt;
        }

        // 2. Append GF(256) (poly 0x11D) Reed-Solomon error-correction codewords.
        uint8_t gen[16]{};
        gen[0] = 1;
        uint8_t root = 1;
        for (int i = 0; i < ecCw; ++i) {
            for (int j = i + 1; j >= 1; --j) {
                gen[j] = uint8_t(gen[j - 1] ^ gfMul(gen[j], root));
            }
            gen[0] = gfMul(gen[0], root);
            root = gfMul(root, 2);
        }
        // Standard RS division (gen[ecCw] == 1 is the leading x^ecCw term).
        uint8_t rem[16]{};
        for (int i = 0; i < dataCw; ++i) {
            const uint8_t factor = uint8_t(cw[i] ^ rem[0]);
            for (int j = 0; j < ecCw - 1; ++j) {
                rem[j] = uint8_t(rem[j + 1] ^ gfMul(gen[ecCw - 1 - j], factor));
            }
            rem[ecCw - 1] = gfMul(gen[0], factor);
        }
        for (int i = 0; i < ecCw; ++i) cw[dataCw + i] = rem[i];

        // 3. Build fixed function pattern mask & base matrix.
        uint8_t isFunc[MaxSize * MaxSize]{};
        uint8_t baseMod[MaxSize * MaxSize]{};
        auto setFunc = [&](int r, int c, bool dark) {
            if (r < 0 || r >= sz || c < 0 || c >= sz) return;
            isFunc[r * MaxSize + c] = 1;
            baseMod[r * MaxSize + c] = dark ? 1 : 0;
        };
        auto drawFinder = [&](int top, int left) {
            for (int dr = -1; dr <= 7; ++dr) {
                for (int dc = -1; dc <= 7; ++dc) {
                    const int r = top + dr, c = left + dc;
                    if (r < 0 || r >= sz || c < 0 || c >= sz) continue;
                    const bool inOuter = (dr >= 0 && dr <= 6 && dc >= 0 && dc <= 6);
                    const bool dark = inOuter && (
                        dr == 0 || dr == 6 || dc == 0 || dc == 6 ||
                        (dr >= 2 && dr <= 4 && dc >= 2 && dc <= 4));
                    setFunc(r, c, dark);
                }
            }
        };
        drawFinder(0, 0);
        drawFinder(0, sz - 7);
        drawFinder(sz - 7, 0);
        // Timing patterns
        for (int i = 8; i < sz - 8; ++i) {
            setFunc(6, i, (i & 1) == 0);
            setFunc(i, 6, (i & 1) == 0);
        }
        // Alignment pattern (Version 2 & 3)
        if (alignPos > 0) {
            for (int dr = -2; dr <= 2; ++dr) {
                for (int dc = -2; dc <= 2; ++dc) {
                    const int ad = std::abs(dr) > std::abs(dc) ? std::abs(dr) : std::abs(dc);
                    setFunc(alignPos + dr, alignPos + dc, ad != 1);
                }
            }
        }
        // Reserve format info cells & dark module
        for (int i = 0; i <= 8; ++i) {
            if (i != 6) {
                if (!isFunc[8 * MaxSize + i]) setFunc(8, i, false);
                if (!isFunc[i * MaxSize + 8]) setFunc(i, 8, false);
            }
        }
        for (int i = 0; i < 8; ++i) {
            setFunc(8, sz - 1 - i, false);
            if (i < 7) setFunc(sz - 1 - i, 8, false);
        }
        setFunc(4 * ver + 9, 8, true);

        // 4. Evaluate all 8 standard data masks and keep the lowest-penalty matrix!
        int bestPenalty = 0x7FFFFFFF;
        uint8_t trial[MaxSize * MaxSize]{};
        const int totalBits = (dataCw + ecCw) * 8;
        for (int mask = 0; mask < 8; ++mask) {
            std::memcpy(trial, baseMod, sizeof(trial));
            int bitIdx = 0;
            bool upward = true;
            for (int right = sz - 1; right >= 1; right -= 2) {
                if (right == 6) --right;
                for (int step = 0; step < sz; ++step) {
                    const int r = upward ? (sz - 1 - step) : step;
                    for (int k = 0; k < 2; ++k) {
                        const int c = right - k;
                        if (isFunc[r * MaxSize + c]) continue;
                        bool dark = false;
                        if (bitIdx < totalBits) {
                            dark = ((cw[bitIdx >> 3] >> (7 - (bitIdx & 7))) & 1u) != 0;
                            ++bitIdx;
                        }
                        if (maskInvert(mask, r, c)) dark = !dark;
                        trial[r * MaxSize + c] = dark ? 1 : 0;
                    }
                }
                upward = !upward;
            }
            applyFormat(trial, mask);
            const int pen = evalPenalty(trial);
            if (pen < bestPenalty) {
                bestPenalty = pen;
                std::memset(modules, 0, sizeof(modules));
                for (int r = 0; r < sz; ++r) {
                    for (int c = 0; c < sz; ++c) {
                        if (trial[r * MaxSize + c]) {
                            const int bitIdxOut = r * sz + c;
                            modules[bitIdxOut >> 3] |= uint8_t(1u << (bitIdxOut & 7));
                        }
                    }
                }
            }
        }
        ready = true;
        return true;
    }

    bool valid() const { return ready; }
    int size() const { return sz; }
    bool at(int r, int c) const {
        if (!ready || r < 0 || r >= sz || c < 0 || c >= sz) return false;
        const int bitIdx = r * sz + c;
        return ((modules[bitIdx >> 3] >> (bitIdx & 7)) & 1u) != 0;
    }

private:
    bool ready = false;
    int ver = 0, sz = 0, dataCw = 0, ecCw = 0, alignPos = 0;
    // Compact 1-bit packed module matrix (106 B vs 841 B -> saves 735 B Internal SRAM!)
    uint8_t modules[(MaxSize * MaxSize + 7) / 8]{};

    static uint8_t gfMul(uint8_t a, uint8_t b) {
        uint8_t p = 0;
        for (int i = 0; i < 8; ++i) {
            if (b & 1u) p ^= a;
            const bool hi = (a & 0x80u) != 0;
            a = uint8_t(a << 1);
            if (hi) a ^= 0x1Du;
            b >>= 1;
        }
        return p;
    }

    static bool maskInvert(int mask, int r, int c) {
        switch (mask) {
            case 0: return ((r + c) & 1) == 0;
            case 1: return (r & 1) == 0;
            case 2: return (c % 3) == 0;
            case 3: return ((r + c) % 3) == 0;
            case 4: return (((r / 2) + (c / 3)) & 1) == 0;
            case 5: return ((r * c) % 2 + (r * c) % 3) == 0;
            case 6: return (((r * c) % 2 + (r * c) % 3) & 1) == 0;
            default: return (((r + c) % 2 + (r * c) % 3) & 1) == 0;
        }
    }

    void applyFormat(uint8_t *m, int mask) const {
        // ECC Level L = 0b01; BCH(15,5) generator 0x537 XOR 0x5412
        const uint32_t data = (1u << 3) | uint32_t(mask & 7);
        uint32_t rem = data << 10;
        for (int i = 4; i >= 0; --i) {
            if (rem & (1u << (i + 10))) rem ^= (0x537u << i);
        }
        const uint32_t bits = ((data << 10) | rem) ^ 0x5412u;
        // Avoid Arduino.h's `#define bit(b) (1UL << (b))` macro hijacking calls on ESP32-S3.
        auto getBit = [&](int idx) -> uint8_t { return uint8_t((bits >> idx) & 1u); };
        // Copy 1 around top-left finder
        for (int i = 0; i <= 5; ++i) m[8 * MaxSize + i] = getBit(14 - i);
        m[8 * MaxSize + 7] = getBit(8);
        m[8 * MaxSize + 8] = getBit(7);
        m[7 * MaxSize + 8] = getBit(6);
        for (int i = 0; i <= 5; ++i) m[(5 - i) * MaxSize + 8] = getBit(5 - i);
        // Copy 2 along bottom-left and top-right finders
        for (int i = 0; i < 7; ++i) m[(sz - 1 - i) * MaxSize + 8] = getBit(14 - i);
        for (int i = 0; i < 8; ++i) m[8 * MaxSize + (sz - 8 + i)] = getBit(7 - i);
    }

    int evalPenalty(const uint8_t *m) const {
        int pen = 0;
        // Rule 1: runs of 5+ identical modules in rows & cols
        for (int r = 0; r < sz; ++r) {
            int runR = 1, runC = 1;
            for (int c = 1; c < sz; ++c) {
                if (m[r * MaxSize + c] == m[r * MaxSize + c - 1]) {
                    if (++runR == 5) pen += 3;
                    else if (runR > 5) pen += 1;
                } else runR = 1;
                if (m[c * MaxSize + r] == m[(c - 1) * MaxSize + r]) {
                    if (++runC == 5) pen += 3;
                    else if (runC > 5) pen += 1;
                } else runC = 1;
            }
        }
        // Rule 2: 2x2 solid blocks
        for (int r = 0; r < sz - 1; ++r) {
            for (int c = 0; c < sz - 1; ++c) {
                const uint8_t v = m[r * MaxSize + c];
                if (v == m[r * MaxSize + c + 1] && v == m[(r + 1) * MaxSize + c] && v == m[(r + 1) * MaxSize + c + 1]) {
                    pen += 3;
                }
            }
        }
        // Rule 4: dark ratio balance
        int dark = 0;
        for (int r = 0; r < sz; ++r)
            for (int c = 0; c < sz; ++c) dark += m[r * MaxSize + c];
        const int pct = (dark * 100) / (sz * sz);
        pen += (std::abs(pct - 50) / 5) * 10;
        return pen;
    }
};

} // namespace aquarium
