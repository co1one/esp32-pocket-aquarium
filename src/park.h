#pragma once
#include "scene.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace aquarium {
namespace park {
enum Game : uint8_t { Feed, Maze, Coins, Grow, Guard, Claw, Pairs, Balance, Games };
enum Page : uint8_t {
    Closed,
    Lobby,
    Levels,
    Play,
    Pause,
    Exit,
    Result,
    Profile,
    Shop,
    Cabinet,
    Controls,
    Replace
};
enum NoticeKind : uint8_t {
    NoticeNone = 0,
    NoticeUnlockGames,
    NoticeLowPearls,
    NoticeRecalibrated,
    NoticeReadOnly,
    NoticePartialRecovery,
    NoticeUnlockLevel,
    NoticeUnlockSkin,
    NoticeTankTreat
};
enum UnlockBanner : uint8_t {
    BannerNone = 0,
    BannerPinkFood,
    BannerGreenFood,
    BannerGoldPuffer,
    BannerSpottedPuffer
};

enum class SlotReadStatus : uint8_t {
    Ok = 0,
    NotFound,
    Oversized,
    ReadError,
    Corrupted
};

enum class ParkLoadStatus : uint8_t {
    Empty = 0,
    Loaded,
    Recovered,
    Corrupted,
    ReadError,
    UnsupportedVersion,
    Oversized
};

enum class ParkSaveError : uint8_t {
    None = 0,
    ReadOnly,
    EncodeInvalid,
    BufferTooSmall,
    WriteFailed
};

enum class TimeSource : uint8_t {
    Invalid = 0,
    RtcUncalibrated,
    ManualUser,
    PhoneAutoSync,
    NetworkTrusted,
    HostSystem
};

enum class ForegroundOwner : uint8_t {
    Aquarium = 0,
    Park,
    SunriseOverlay,
    AlarmOverlay
};

inline bool isTrustedAuthority(TimeSource src) {
    return src == TimeSource::NetworkTrusted || src == TimeSource::HostSystem;
}
inline bool isAuthoritativeTimeSource(TimeSource src) {
    return isTrustedAuthority(src) || src == TimeSource::PhoneAutoSync;
}

// B18: Shared RTC / NTP / Phone / Manual time-source tracker (used identically by
// aquarium.ino and host unit tests). Guarantees recovery from Invalid -> RtcUncalibrated
// when hardware RTC later yields a valid date, while never fabricating NetworkTrusted.
struct RtcTimeSourceTracker {
    TimeSource source = TimeSource::RtcUncalibrated;
    CalendarDate lastObservedDate{};
    uint32_t lastObservedMs = 0u;
    bool hasObserved = false;

    bool onRtcDateRead(CalendarDate d, uint32_t nowMs) {
        if (!d.valid()) return false;
        bool jumped = false;
        if (source == TimeSource::Invalid) {
            source = TimeSource::RtcUncalibrated;
        } else if (hasObserved && lastObservedDate.valid() && d.code() != lastObservedDate.code()) {
            const int32_t dayDelta = julianDayNumber(d) - julianDayNumber(lastObservedDate);
            const int32_t maxPlausibleDays = 1 + int32_t(uint32_t(nowMs - lastObservedMs) / 86400000UL);
            if (dayDelta < 0 || dayDelta > maxPlausibleDays) {
                source = TimeSource::RtcUncalibrated;
                jumped = true;
            }
        }
        lastObservedDate = d;
        lastObservedMs = nowMs;
        hasObserved = true;
        return jumped;
    }

    void onClockUnavailable() { source = TimeSource::Invalid; }

    void onFallbackDateRead(CalendarDate d, uint32_t nowMs) {
        if (!d.valid()) return;
        if (source == TimeSource::Invalid) source = TimeSource::RtcUncalibrated;
        lastObservedDate = d;
        lastObservedMs = nowMs;
        hasObserved = true;
    }

    void onExplicitTimeSync(TimeSource newSrc, CalendarDate d, uint32_t nowMs) {
        source = newSrc;
        if (d.valid()) {
            lastObservedDate = d;
            lastObservedMs = nowMs;
            hasObserved = true;
        }
    }

    TimeSource effectiveForDate(CalendarDate d) const {
        return d.valid() ? source : TimeSource::Invalid;
    }
};

// Single source of truth for foreground visibility & input ownership shared by
// aquarium.ino, simulator/main.cpp, and host integration tests.
inline ForegroundOwner resolveParkForeground(bool parkActive, bool sunriseWakeNeeded, bool alarmRinging) {
    if (alarmRinging) return ForegroundOwner::AlarmOverlay;
    if (sunriseWakeNeeded) return ForegroundOwner::SunriseOverlay;
    return parkActive ? ForegroundOwner::Park : ForegroundOwner::Aquarium;
}
inline bool parkIsForegroundVisible(bool parkActive, bool sunriseWakeNeeded, bool alarmRinging) {
    return resolveParkForeground(parkActive, sunriseWakeNeeded, alarmRinging) == ForegroundOwner::Park;
}
inline bool parkAcceptsTouch(bool parkActive, bool sunriseWakeNeeded, bool alarmRinging,
                             bool shutdownOverlay = false) {
    return !shutdownOverlay && parkIsForegroundVisible(parkActive, sunriseWakeNeeded, alarmRinging);
}

constexpr int Stages = 6;
constexpr uint32_t SaveMagicV1 = 0x504b0201u;
constexpr uint32_t SaveMagicV2 = 0x32304b50u; // "PK02" wire family (v2, v3, v4, v5, v6)
constexpr uint16_t SaveVersionV2 = 2u;
constexpr uint16_t SaveVersionV3 = 3u;
constexpr uint16_t SaveVersionV4 = 4u;
constexpr uint16_t SaveVersionV5 = 5u;
constexpr uint16_t SaveVersionV6 = 6u;
constexpr uint16_t SaveVersionCurrent = 7u;
constexpr size_t IdleEncodedSaveBytes = 235u; // PK02 v6/v7 idle wire size (214 B v5 + 20 B Track O + 1 B originFlags)
constexpr size_t MaxEncodedSaveBytes = 448u;  // Worst-case Grow L6 active = 235 + 208 = 443 B <= 448 B
constexpr size_t LegacySaveV1Bytes = 600u;
constexpr size_t ParkSlotBufBytes =
    MaxEncodedSaveBytes > LegacySaveV1Bytes ? MaxEncodedSaveBytes : LegacySaveV1Bytes;
constexpr uint8_t DailyOriginLegacyV4Cutoff = 1u; // Explicit migration flag: offline PK02 v4 save with non-zero cutoff
constexpr uint32_t MaxSafePearls = 10000000u;
constexpr float LegacyUndershootEps = -0.12f; // Max single-step dt=-0.10f legacy float undershoot
constexpr float MaxRoundTimerSec = 3599.9f;   // Pairs saturates cleanly below 3600s validation cap

inline float limit(float x, float a, float b) { return std::max(a, std::min(x, b)); }
inline bool near(float x, float y, float a, float b, float radius) {
    return (x - a) * (x - a) + (y - b) * (y - b) < radius * radius;
}
inline int bits(unsigned mask) {
    int n = 0;
    while (mask) {
        n += mask & 1;
        mask >>= 1;
    }
    return n;
}
inline uint32_t crc32Bytes(const uint8_t *p, size_t n) {
    uint32_t c = ~0u;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int j = 0; j < 8; j++)
            c = (c >> 1) ^ ((c & 1) ? 0xedb88320u : 0u);
    }
    return ~c;
}
inline bool validDateCode(uint32_t yyyymmdd) {
    if (yyyymmdd < 20240101u || yyyymmdd > 20991231u) return false;
    const uint16_t y = static_cast<uint16_t>(yyyymmdd / 10000u);
    const uint8_t m = static_cast<uint8_t>((yyyymmdd / 100u) % 100u);
    const uint8_t d = static_cast<uint8_t>(yyyymmdd % 100u);
    if (m < 1u || m > 12u || d < 1u) return false;
    static constexpr uint8_t kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (y % 4u == 0u) && (y % 100u != 0u || y % 400u == 0u);
    const uint8_t maxD = (m == 2u && leap) ? 29u : kDays[m - 1u];
    return d <= maxD;
}
inline uint32_t dateCodeToJdn(uint32_t yyyymmdd) {
    if (!validDateCode(yyyymmdd)) return 0u;
    const CalendarDate cd{static_cast<uint16_t>(yyyymmdd / 10000u),
                          static_cast<uint8_t>((yyyymmdd / 100u) % 100u),
                          static_cast<uint8_t>(yyyymmdd % 100u)};
    const int32_t j = julianDayNumber(cd);
    return j > 0 ? static_cast<uint32_t>(j) : 0u;
}
inline bool validJdn(uint32_t j) {
    return j >= dateCodeToJdn(20240101u) && j <= dateCodeToJdn(20991231u);
}
inline const char *parkLoadStatusAscii(ParkLoadStatus st) {
    switch (st) {
    case ParkLoadStatus::Empty: return "EMPTY";
    case ParkLoadStatus::Loaded: return "LOADED";
    case ParkLoadStatus::Recovered: return "RECOVERED";
    case ParkLoadStatus::Corrupted: return "CORRUPTED";
    case ParkLoadStatus::ReadError: return "READ_ERROR";
    case ParkLoadStatus::UnsupportedVersion: return "UNSUPPORTED_VERSION";
    case ParkLoadStatus::Oversized: return "OVERSIZED";
    }
    return "UNKNOWN";
}
inline const char *parkSaveErrorAscii(ParkSaveError err) {
    switch (err) {
    case ParkSaveError::None: return "NONE";
    case ParkSaveError::ReadOnly: return "READ_ONLY";
    case ParkSaveError::EncodeInvalid: return "ENCODE_INVALID";
    case ParkSaveError::BufferTooSmall: return "BUFFER_TOO_SMALL";
    case ParkSaveError::WriteFailed: return "WRITE_FAILED";
    }
    return "UNKNOWN";
}

struct Actor {
    float x = 0, y = 0, v = 0, phase = 0;
    int kind = 0;
};
struct Round {
    Game game = Feed;
    int level = 0, score = 0, hp = 3, combo = 0, moves = 0, first = -1, second = -1;
    int last = -1, food = 0, claw = 0, item = -1, miss = 0;
    float x = 160, y = 126, vx = 0, vy = 0, t = 0, fx = 0, shield = 0, slow = 0, hold = 0;
    Actor a[10]{};
    uint8_t cards[16]{};
    uint16_t matched = 0;
    int target() const {
        const int goals[] = {3 + level,     1,         8 + 4 * level, 4 + level, 12 + 4 * level,
                             2 + level / 2, 2 + level, 6 + 2 * level};
        return goals[game];
    }
    int count() const {
        if (game == Feed) return level < 2 ? 1 : level < 4 ? 2 : 3;
        if (game == Claw) return 6;
        if (game == Guard) return (level >= 2 ? 4 : 3) + level;
        return (game == Grow ? 4 : 2) + level;
    }
    int moveCap() const { return 3 * target() + 1; }
    int seconds() const {
        if (game == Balance) return target() * 3;
        if (game == Feed) return 50 - level * 2;
        if (game == Guard) return target();
        return 60;
    }
    int columns() const { return target() <= 2 ? 2 : target() <= 3 ? 3 : 4; }
    int rows() const { return (target() * 2 + columns() - 1) / columns(); }
    int walls() const { return 2 + level / 2; }
    int wallX(int i) const { return (i + 1) * 320 / (walls() + 1); }
    bool lower(int i) const { return (i + level) % 2 == 0; }
    int gateY(int i) const { return lower(i) ? 181 : 99; }
    int barrierX() const { return 160 + int(99 * sinf(t * 1.8f)); }
    float nestX() const { return 158 + level * 13 * sinf(t * .61f); }
    float nestY() const { return 134 + level * 8 * cosf(t * .83f); }
    int starX() const { return 85 + int(45 * sinf(t * 1.2f)); }
    int starY() const { return 134 + int(52 * cosf(t * 1.2f)); }
    int kelpX() const { return 208 + int(38 * cosf(t * 2)); }
    int kelpY() const { return 128 + int(38 * sinf(t * 2)); }
    // B14 & B24: Single source of truth for Maze walls/goal, Claw geometry/kinematics, and Feed kinematics.
    static constexpr float MazeMinX = 13.f;
    static constexpr float MazeMaxX = 307.f;
    static constexpr float MazeMinY = 53.f;
    static constexpr float MazeMaxY = 227.f;
    static constexpr float MazeSpawnX = 25.f;
    static constexpr float MazeSpawnY = 128.f;
    static constexpr float MazeWallHalfWidth = 14.f;
    static constexpr float MazePortalX = 94.f;
    static constexpr float MazePortalY = 142.f;
    static constexpr float MazePortalExitX = 224.f;
    static constexpr float MazePortalExitY = 62.f;
    static constexpr float MazeDoorMaxX = 258.f;
    static constexpr float MazeSwitchX = 221.f;
    static constexpr float MazeSwitchY = 199.f;
    static constexpr float MazeGoalX = 295.f;
    static constexpr float MazeGoalY = 134.f;
    static constexpr float MazeGoalRadius = 19.f;
    static constexpr float ClawMinX = 24.f;
    static constexpr float ClawMaxX = 296.f;
    static constexpr float ClawTopY = 65.f;
    static constexpr float ClawBottomY = 167.f;
    static constexpr float ClawDownSpeed = 170.f;
    static constexpr float ClawUpSpeed = 139.f;
    static constexpr float ClawSlotOriginX = 31.f;
    static constexpr float ClawSlotStepX = 51.f;
    static constexpr float ClawGrabRadius = 17.5f;
    static constexpr float FeedMinX = 15.f;
    static constexpr float FeedMaxX = 305.f;
    static constexpr float FeedSpawnY = 56.f;
    static constexpr float FeedStartY = 57.f;
    static constexpr float FeedMissY = 222.f;
    static constexpr float FeedMouthY = 187.f;
    static constexpr float FeedMouthRadius = 24.f;
    static constexpr float FeedDropSpeed = 76.f;
    static constexpr float FeedFastSpeed = 143.f;
    static constexpr float FeedSlowY = 142.f;
    static constexpr float FeedSlowFactor = 0.64f;
    static constexpr float FeedHoldSec = 1.2f;
    static constexpr float FeedFxHitSec = 0.52f;
    static constexpr float FeedFxMissSec = 0.48f;
    bool atMazeGoal() const { return near(x, y, MazeGoalX, MazeGoalY, MazeGoalRadius); }
    bool mazeBlocked(float px, float py) const {
        for (int i = 0; i < walls(); i++) {
            if (fabsf(px - float(wallX(i))) < MazeWallHalfWidth &&
                (lower(i) ? py < float(gateY(i)) : py > float(gateY(i)))) {
                return true;
            }
        }
        return false;
    }
    float feedFishX(int i, float elapsed) const {
        const float n = float(count());
        return (float(i) + .5f) * 320.f / n +
               (level ? (.33f * 320.f / n) * sinf(elapsed * (1.f + level * .15f) + float(i)) : 0.f);
    }
    static float feedMinDropSec(float toY, int lvl) {
        if (toY <= FeedStartY) return 0.f;
        if (lvl >= 3 && toY > FeedSlowY) {
            return (FeedSlowY - FeedStartY) / FeedFastSpeed +
                   (toY - FeedSlowY) / (FeedFastSpeed * FeedSlowFactor);
        }
        return (toY - FeedStartY) / FeedFastSpeed;
    }
    // Conservative physical lower bound on elapsed Feed time derived strictly from real Feed kinematics.
    float feedMinElapsedSec() const {
        const int misses = std::max(0, 3 - hp);
        const int completed = score + misses;
        const float hitDropMin = std::max(0.f, feedMinDropSec(FeedMouthY - FeedMouthRadius, level) - 0.04f);
        const float missY = (level >= 3) ? 123.f : (FeedMouthY - FeedMouthRadius);
        const float missDropMin = std::max(0.f, feedMinDropSec(missY, level) - 0.04f);
        float minSec = 0.f;
        if (completed > 0) {
            minSec += float(score) * hitDropMin + float(misses) * missDropMin + float(completed - 1) * 0.44f;
            if (fx > 0.f) {
                minSec += std::max(0.f, 0.46f - fx - 0.04f);
            } else if (vy > 0.f && y > FeedStartY) {
                minSec += 0.44f + std::max(0.f, feedMinDropSec(y, level) - 0.04f);
            }
        } else if (vy > 0.f && y > FeedStartY) {
            minSec += std::max(0.f, feedMinDropSec(y, level) - 0.04f);
        }
        return minSec;
    }
    float clawSpeed() const { return 83.f + 7.f * float(level); }
    int clawNearestItem() const { return int(limit(roundf((x - ClawSlotOriginX) / ClawSlotStepX), 0.f, 5.f)); }
};

// Self-contained snapshot: rewards, 64-day daily claim history + irrevocable
// expiration cutoff, collected items, and resumable round share one atomic
// commit point. Serialized via explicit little-endian wire format (PK02 v4,
// backward-compatible with PK02 v3, PK02 v2, and legacy 600 B V1).
struct Save {
    uint32_t magic = SaveMagicV2, seq = 0, seed = 0x81bb74u, earned = 0, spent = 0, day = 0, coins = 0,
             pairWins = 0;
    int best[Games][Stages]{}, wins[Games]{}, combo = 0;
    uint16_t toys = 0;
    uint8_t recent[6]{}, completed[Games]{}, owned = 0, fish = 0, ach = 0, sensitivity = 1, skin = 0;
    uint8_t streak = 0, hasRound = 0;
    // PK02 v6/v7 three-track daily-challenge claim history (58 B):
    // - Track T (Authoritative: NetworkTrusted / HostSystem):
    //     dailyAnchorJdn + dailyMask (64-day sliding window) + dailyCutoffJdn (irrevocable cutoff)
    //     + dailyFlags (bit0: Track T established on an authoritative clock).
    // - Track U (Pre-NTP offline / Quarantined future anomalies / Legacy offline history):
    //     dailyHighJdn + dailyHighMask (64-day window) + dailyUntrustedMinJdn + dailyUntrustedCutoffJdn
    // - Track O (Active post-NTP offline continuation, isolated from quarantined Track U anomalies):
    //     dailyOfflineJdn + dailyOfflineMask (64-day window) + dailyOfflineMinJdn + dailyOfflineCutoffJdn
    // - dailyOriginFlags (bit0 = DailyOriginLegacyV4Cutoff): explicit migration-origin bit set ONLY
    //     when migrating an offline PK02 v4 save with non-zero cutoff; cleared permanently on first NTP.
    uint32_t dailyAnchorJdn = 0;
    uint64_t dailyMask = 0;
    uint32_t dailyHighJdn = 0;
    uint64_t dailyHighMask = 0;
    uint32_t dailyCutoffJdn = 0;
    uint8_t dailyFlags = 0;
    uint32_t dailyUntrustedMinJdn = 0;
    uint32_t dailyUntrustedCutoffJdn = 0;
    uint32_t dailyOfflineJdn = 0;
    uint64_t dailyOfflineMask = 0;
    uint32_t dailyOfflineMinJdn = 0;
    uint32_t dailyOfflineCutoffJdn = 0;
    uint8_t dailyOriginFlags = 0;
    // V7 stores isolated offline claims outside the masks without sealing unplayed gaps.
    uint16_t isolated[2]{};
    // V7 pairs each minimum with one isolated day in the same 32-bit wire slot.
    // Day IDs from 2024 through 2099 fit in 16 bits. Zero denotes an absent date.
    static uint16_t dayId(uint32_t j) {
        return j ? uint16_t(j - dateCodeToJdn(20240101u) + 1u) : 0u;
    }
    static uint32_t isolatedDay(uint16_t id) {
        return id ? dateCodeToJdn(20240101u) + id - 1u : 0u;
    }
    bool hasIsolated(uint32_t j) const {
        return j && (isolatedDay(isolated[0]) == j || isolatedDay(isolated[1]) == j);
    }
    Round r{};
    uint32_t crc = 0;

    static uint32_t earliestSetBitJdn(uint32_t anchor, uint64_t mask) {
        if (anchor == 0u || mask == 0ULL) return 0u;
        for (int k = 63; k >= 0; k--) {
            if (((mask >> k) & 1ULL) != 0ULL) {
                return anchor > uint32_t(k) ? (anchor - uint32_t(k)) : 0u;
            }
        }
        return anchor;
    }

    void seedDailyHistoryFromLegacyDay() {
        const uint32_t j = dateCodeToJdn(day);
        dailyAnchorJdn = 0u;
        dailyMask = 0ULL;
        dailyCutoffJdn = 0u;
        dailyFlags = 0u;
        dailyOfflineJdn = 0u;
        dailyOfflineMask = 0ULL;
        dailyOfflineMinJdn = 0u;
        dailyOfflineCutoffJdn = 0u;
        dailyOriginFlags = 0u;
        isolated[0] = isolated[1] = 0;
        if (j != 0u) {
            // Place legacy unattributed day into Track U so bogus future RTC dates still recover on NTP,
            // while preventing repeat claims on that legacy day.
            dailyHighJdn = j;
            dailyHighMask = 1ULL;
            dailyUntrustedMinJdn = j;
            dailyUntrustedCutoffJdn = 0u;
        } else {
            dailyHighJdn = 0u;
            dailyHighMask = 0ULL;
            dailyUntrustedMinJdn = 0u;
            dailyUntrustedCutoffJdn = 0u;
        }
    }

    int reachableOpen() const {
        int openCnt = 3;
        for (int pass = 0; pass < Games; pass++) {
            int clr = 0;
            for (int g = 0; g < openCnt; g++)
                clr += bits(completed[g]);
            const int next = std::min(int(Games), 3 + clr);
            if (next == openCnt) break;
            openCnt = next;
        }
        return openCnt;
    }

    bool coreValid() const {
        if (spent > earned || earned > MaxSafePearls) return false;
        if (sensitivity >= 3 || skin >= 3 || hasRound > 1) return false;
        if (toys > 0x0FFFu || owned > 0x3Fu || fish > 0x0Fu || ach > 0x0Fu) return false;
        if (combo < 0 || combo > 65535) return false;
        if (day != 0u && !validDateCode(day)) return false;
        if (dailyFlags > 1u) return false;
        if (dailyOriginFlags > DailyOriginLegacyV4Cutoff) return false;
        for (auto id : isolated) if (id && !validJdn(isolatedDay(id))) return false;
        // Track T invariants
        if (dailyAnchorJdn == 0u && (dailyMask != 0ULL || dailyCutoffJdn != 0u)) return false;
        if (dailyAnchorJdn != 0u && !validJdn(dailyAnchorJdn)) return false;
        // A trusted correction can anchor an empty window without granting a claim.
        if (dailyAnchorJdn && !dailyMask &&
            (!dailyFlags || (!dailyCutoffJdn && dailyHighJdn <= dailyAnchorJdn))) return false;
        if (dailyCutoffJdn != 0u && (!validJdn(dailyCutoffJdn) || dailyCutoffJdn > dailyAnchorJdn)) return false;
        // Track U invariants
        if (dailyHighJdn == 0u &&
            (dailyHighMask != 0ULL || dailyUntrustedMinJdn != 0u || dailyUntrustedCutoffJdn != 0u))
            return false;
        if (dailyHighJdn != 0u) {
            if (!validJdn(dailyHighJdn) || dailyHighMask == 0ULL) return false;
            if (!validJdn(dailyUntrustedMinJdn) || dailyUntrustedMinJdn > dailyHighJdn) return false;
            if (dailyUntrustedCutoffJdn != 0u &&
                (!validJdn(dailyUntrustedCutoffJdn) || dailyUntrustedCutoffJdn < dailyUntrustedMinJdn ||
                 dailyUntrustedCutoffJdn > dailyHighJdn))
                return false;
        }
        // Track O invariants (active post-NTP offline continuation)
        if (dailyOfflineJdn == 0u &&
            (dailyOfflineMask != 0ULL || dailyOfflineMinJdn != 0u || dailyOfflineCutoffJdn != 0u))
            return false;
        if (dailyOfflineJdn != 0u) {
            if (dailyAnchorJdn == 0u) return false;
            if (!validJdn(dailyOfflineJdn) || dailyOfflineMask == 0ULL) return false;
            if (!validJdn(dailyOfflineMinJdn) || dailyOfflineMinJdn > dailyOfflineJdn) return false;
            if (dailyOfflineCutoffJdn != 0u &&
                (!validJdn(dailyOfflineCutoffJdn) || dailyOfflineCutoffJdn < dailyOfflineMinJdn ||
                 dailyOfflineCutoffJdn > dailyOfflineJdn))
                return false;
        }
        // B19: Explicit legacy V4 migration flag is valid ONLY on an offline-migrated pre-NTP save with cutoff.
        if ((dailyOriginFlags & DailyOriginLegacyV4Cutoff) != 0u) {
            if (dailyAnchorJdn != 0u || dailyHighJdn == 0u || dailyUntrustedCutoffJdn == 0u) return false;
        }
        if (day != 0u) {
            const uint32_t dj = dateCodeToJdn(day);
            if (dj == 0u) return false;
            const bool inT = (dailyAnchorJdn >= dj) && ((dailyAnchorJdn - dj) < 64u) &&
                             (((dailyMask >> (dailyAnchorJdn - dj)) & 1ULL) != 0ULL);
            const bool inTCut = (dailyCutoffJdn != 0u && dj <= dailyCutoffJdn);
            const bool inU = (dailyHighJdn >= dj) && ((dailyHighJdn - dj) < 64u) &&
                             (((dailyHighMask >> (dailyHighJdn - dj)) & 1ULL) != 0ULL);
            const bool inUCut = (dailyUntrustedCutoffJdn != 0u && dj >= dailyUntrustedMinJdn &&
                                 dj <= dailyUntrustedCutoffJdn);
            const bool inO = (dailyOfflineJdn >= dj) && ((dailyOfflineJdn - dj) < 64u) &&
                             (((dailyOfflineMask >> (dailyOfflineJdn - dj)) & 1ULL) != 0ULL);
            const bool inOCut = (dailyOfflineCutoffJdn != 0u && dj >= dailyOfflineMinJdn &&
                                 dj <= dailyOfflineCutoffJdn);
            if (!inT && !inTCut && !inU && !inUCut && !inO && !inOCut && !hasIsolated(dj)) return false;
        }
        for (auto id : recent)
            if (id > 12) return false;
        // B06: Each game unlocks stages sequentially (only contiguous low-bit prefixes 0x00..0x3F are legal).
        for (auto c : completed)
            if (c > 0x3Fu || (c & uint8_t(c + 1u)) != 0u) return false;
        for (int g = 0; g < Games; g++) {
            if (wins[g] < 0 || wins[g] > 65535) return false;
            for (int l = 0; l < Stages; l++)
                if (best[g][l] < 0 || best[g][l] > 65535) return false;
        }
        // B06: Locked games cannot contain forged completions/wins to bootstrap unlocking themselves.
        const int reach = reachableOpen();
        for (int g = reach; g < Games; g++)
            if (completed[g] != 0u || wins[g] != 0) return false;
        // Skin consistency: Gold Puffer requires Shop #2 or Guard L2; Spotted Puffer requires Guard L6.
        if (skin == 1 && !((owned & 4u) || (completed[Guard] & 2u))) return false;
        if (skin == 2 && !(completed[Guard] & 32u)) return false;
        return true;
    }

    bool roundValid() const {
        if (r.game >= Games || r.level < 0 || r.level >= Stages) return false;
        // B06: Active round must reference an actually unlocked game and stage.
        if (int(r.game) >= open() || r.level >= available(r.game)) return false;
        if (r.score < 0 || r.score >= r.target() || r.hp <= 0 || r.hp > 3 || r.combo < 0 || r.combo > 65535 ||
            r.moves < 0 || r.moves > 65535 || r.miss < 0 || r.miss > 255)
            return false;
        // B09-C: Only Feed accumulates round combo, and round combo cannot exceed round score.
        if (r.game == Feed ? (r.combo > r.score) : (r.combo != 0)) return false;
        if (r.food < 0 || r.food > 2 || r.claw < 0 || r.claw > 2) return false;
        if (r.game == Feed && r.food >= r.count()) return false;
        if (r.first < -1 || r.first >= 16 || r.second < -1 || r.second >= 16 || r.item < -1 || r.item >= 6)
            return false;
        if (r.game == Claw && r.claw != 2 && r.item >= 0) return false;
        if (r.second >= 0 && (r.first < 0 || r.first == r.second)) return false;

        if (!std::isfinite(r.x) || !std::isfinite(r.y) || !std::isfinite(r.vx) || !std::isfinite(r.vy) ||
            !std::isfinite(r.t) || !std::isfinite(r.fx) || !std::isfinite(r.shield) || !std::isfinite(r.slow) ||
            !std::isfinite(r.hold))
            return false;
        if (r.x < -100.f || r.x > 420.f || r.y < -100.f || r.y > 340.f || fabsf(r.vx) > 2000.f ||
            fabsf(r.vy) > 2000.f)
            return false;
        if (r.t < 0.f || r.t > 3600.f || r.fx < 0.f || r.fx > 5.f || r.shield < 0.f || r.shield > 5.f ||
            r.slow < 0.f || r.slow > 6.f || r.hold < 0.f || r.hold > 60.f)
            return false;
        if (r.game != Pairs && r.t >= float(r.seconds())) return false;

        // Per-game gameplay invariants (B09, B14-A/B/C, B24-A/B & Section 5.5):
        // Guarantee no recovered round can auto-win, stay stuck in walls, or become unsavable.
        if (r.game == Feed) {
            if (r.shield != 0.f || r.slow != 0.f || r.hold > 1.25f || r.fx > 0.55f) return false;
            if (r.x < Round::FeedMinX - 0.5f || r.x > Round::FeedMaxX + 0.5f || fabsf(r.vx) > 165.f) return false;
            if (r.y < Round::FeedSpawnY - 0.5f || r.y > Round::FeedMissY + 0.5f) return false;
            const bool vyValid = (r.vy == 0.f) || (fabsf(r.vy - Round::FeedDropSpeed) <= 0.5f) ||
                                 (fabsf(r.vy - Round::FeedFastSpeed) <= 0.5f);
            if (!vyValid) return false;
            // B24-A: Stationary/waiting/post-fx pellet must remain at top spawn height (56..57).
            if (r.vy == 0.f && r.y > Round::FeedStartY + 0.5f) return false;
            if (r.fx > 0.f && (r.vy != 0.f || r.y > Round::FeedStartY + 0.5f)) return false;
            if (r.vy > 0.f && (r.fx > 0.f || r.hold > 0.01f)) return false;
            // B24-A: Actively falling pellet cannot already be inside barrier or any fish mouth circle,
            // because Park::feed() resolves hits/misses and resets y=FeedSpawnY before returning.
            if (r.vy > 0.f) {
                if (r.level >= 3 && fabsf(r.y - 132.f) < 9.f && fabsf(r.x - float(r.barrierX())) < 23.f) return false;
                for (int i = 0; i < r.count(); i++) {
                    if (near(r.x, r.y, r.a[i].x, Round::FeedMouthY, Round::FeedMouthRadius)) return false;
                    if (r.t > 0.02f &&
                        near(r.x, r.y, r.feedFishX(i, r.t), Round::FeedMouthY, Round::FeedMouthRadius))
                        return false;
                }
            }
            // B24-A: Conservative elapsed time check derived from actual FeedDrop/FastSpeed + fx timings.
            if (r.t + 0.05f < r.feedMinElapsedSec()) return false;
        } else if (r.game == Maze) {
            if (r.slow != 0.f || r.shield > 1.45f) return false;
            if (r.hold != 0.f && r.hold != 1.f) return false;
            if (r.level < 5 && r.hold != 0.f) return false;
            if (r.x < Round::MazeMinX - 0.5f || r.x > Round::MazeMaxX + 0.5f ||
                r.y < Round::MazeMinY - 0.5f || r.y > Round::MazeMaxY + 0.5f)
                return false;
            if (fabsf(r.vx) > 110.f || fabsf(r.vy) > 110.f) return false;
            // B24-B: Reuse exact Park::maze() wall-collision check + Stage 6 locked door & pre-start spawn check.
            if (r.mazeBlocked(r.x, r.y)) return false;
            if (r.level == 5 && r.hold < 1.f && r.x > Round::MazeDoorMaxX + 0.5f) return false;
            if (r.t < 0.89f &&
                (fabsf(r.vx) > 0.01f || fabsf(r.vy) > 0.01f ||
                 fabsf(r.x - Round::MazeSpawnX) > 0.5f || fabsf(r.y - Round::MazeSpawnY) > 0.5f))
                return false;
            if (r.atMazeGoal()) return false;
        } else if (r.game == Coins) {
            if (r.slow != 0.f || r.shield > 1.45f) return false;
        } else if (r.game == Grow) {
            if (r.slow != 0.f || r.shield > 1.45f) return false;
        } else if (r.game == Guard) {
            if (r.shield > 3.05f || r.slow > 4.05f) return false;
            if (r.score != int(r.t)) return false;
        } else if (r.game == Claw) {
            if (r.shield != 0.f || r.slow != 0.f || r.miss > 1) return false;
            if (r.fx > 0.85f || (r.fx > 0.f && r.score == 0)) return false;
            if (r.x < Round::ClawMinX - 0.5f || r.x > Round::ClawMaxX + 0.5f) return false;
            if (fabsf(fabsf(r.vx) - r.clawSpeed()) > 0.5f) return false;
            if (r.claw == 0) {
                if (fabsf(r.y - Round::ClawTopY) > 0.5f || r.item != -1) return false;
            } else if (r.claw == 1) {
                if (r.y < Round::ClawTopY - 0.5f || r.y >= Round::ClawBottomY || r.item != -1) return false;
            } else {
                // claw == 2 (ascending): strictly below top, and item/miss must match crane() grab rules.
                if (r.y <= Round::ClawTopY || r.y > 175.f) return false;
                const int nearest = r.clawNearestItem();
                if (r.item >= 0) {
                    if (r.item != nearest || r.miss != 0) return false;
                } else {
                    if (r.miss != 1 || fabsf(r.a[nearest].x - r.x) <= Round::ClawGrabRadius - 0.5f) return false;
                }
            }
            const float phaseMin =
                (r.claw == 1)
                    ? std::max(0.f, (r.y - Round::ClawTopY) / Round::ClawDownSpeed - 0.05f)
                    : (r.claw == 2)
                          ? (0.55f + std::max(0.f, (Round::ClawBottomY - r.y) / Round::ClawUpSpeed - 0.05f))
                          : 0.f;
            const int completedCycles = r.score + ((r.claw != 2 && r.miss > 0) ? r.miss : 0);
            const float minClawTime = float(completedCycles) * 1.25f + phaseMin;
            if (r.t + 0.02f < minClawTime) return false;
        } else if (r.game == Balance) {
            // B09-B: Balance hold time must stay strictly below target, bounded by elapsed t, and match score.
            if (r.shield != 0.f || r.slow != 0.f) return false;
            if (r.hold >= float(r.target()) || r.hold > r.t + 0.05f) return false;
            if (r.score != int(r.hold)) return false;
        }

        // B05 & B09-A: Strict Pairs deck multiplicity, matched-pair consistency, open-card & pending-move bounds.
        if (r.game == Pairs) {
            if (r.shield != 0.f || r.slow != 0.f) return false;
            const int pairs = r.target();
            const int cardCnt = pairs * 2;
            const uint32_t validCardMask = (1u << cardCnt) - 1u;
            if ((r.matched & ~validCardMask) != 0u) return false;
            if (r.first >= cardCnt || r.second >= cardCnt) return false;
            if (r.first >= 0 && ((r.matched & (1u << r.first)) != 0u)) return false;
            if (r.second >= 0 && ((r.matched & (1u << r.second)) != 0u)) return false;
            // B09-A: An already-flipped second card must already have consumed a move and have active flip timer.
            const int minMoves = r.score + (r.second >= 0 ? 1 : 0);
            if (r.moves < minMoves || r.moves > r.moveCap()) return false;
            if (r.moves == r.moveCap() && r.second < 0) return false;
            if (r.second >= 0 && (r.fx <= 0.f || r.fx > 0.60f)) return false;
            if (r.second < 0 && r.fx != 0.f) return false;
            uint8_t totalCnt[8]{};
            uint8_t matchedCnt[8]{};
            for (int i = 0; i < cardCnt; i++) {
                const uint8_t pat = r.cards[i];
                if (pat >= pairs || pat >= 8) return false;
                ++totalCnt[pat];
                if ((r.matched & (1u << i)) != 0u) ++matchedCnt[pat];
            }
            for (int i = cardCnt; i < 16; i++)
                if (r.cards[i] >= 8) return false;
            int matchedPairs = 0;
            for (int k = 0; k < pairs; k++) {
                if (totalCnt[k] != 2u) return false;
                if (matchedCnt[k] != 0u && matchedCnt[k] != 2u) return false;
                if (matchedCnt[k] == 2u) ++matchedPairs;
            }
            if (matchedPairs != r.score) return false;
        } else {
            for (auto id : r.cards)
                if (id >= 8) return false;
        }

        // Per-game Actor kind & finite bounds validation.
        const int activeActors = (r.game == Pairs || r.game == Balance || r.game == Maze) ? 0 : r.count();
        for (int i = 0; i < 10; i++) {
            const auto &a = r.a[i];
            if (!std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(a.v) || !std::isfinite(a.phase))
                return false;
            if (fabsf(a.x) > 2000.f || fabsf(a.y) > 2000.f || fabsf(a.v) > 2000.f || fabsf(a.phase) > 1000.f)
                return false;
            if (i < activeActors) {
                if (r.game == Feed) {
                    if (a.kind < 0 || a.kind >= r.count()) return false;
                    if (r.t > 0.02f && (fabsf(a.x - r.feedFishX(i, r.t)) > 2.5f || fabsf(a.y - 200.f) > 1.0f))
                        return false;
                }
                if (r.game == Coins) {
                    const int maxCoinsKind = (r.level == 0) ? 5 : (r.level < 2) ? 8 : 9;
                    if (a.kind < 0 || a.kind > maxCoinsKind) return false;
                }
                if (r.game == Grow && (a.kind < 0 || a.kind > 2)) return false;
                if (r.game == Guard) {
                    const int maxGuardKind = (r.level < 2) ? 3 : 4;
                    if (a.kind < 0 || a.kind > maxGuardKind) return false;
                }
                if (r.game == Claw) {
                    if (a.kind < 0 || a.kind >= 12) return false;
                    const float expectX = Round::ClawSlotOriginX + Round::ClawSlotStepX * float(i);
                    const float expectY = 179.f + float((i % 2) * 16);
                    if (fabsf(a.x - expectX) > 0.5f || fabsf(a.y - expectY) > 0.5f) return false;
                }
            }
        }
        return true;
    }

    bool fieldsValid() const { return coreValid() && (!hasRound || roundValid()); }

    int cleared() const {
        int n = 0;
        for (auto v : completed)
            n += bits(v);
        return n;
    }
    int open() const { return reachableOpen(); }
    int available(int g) const {
        if (g < 0 || g >= Games) return 0;
        return std::min(Stages, 1 + bits(completed[g]));
    }
    int pearls() const { return earned >= spent ? int(earned - spent) : 0; }
};

struct DecodeMeta {
    bool isFutureVersion = false;
    bool migratedFromLegacyV1 = false;
    bool migratedFromOlderV2Family = false;
    bool roundDropped = false;
    uint16_t formatVersion = 0;
    uint32_t seq = 0;
};

namespace detail {
struct LegacyRoundV1 {
    Game game = Feed;
    int level = 0, score = 0, hp = 3, combo = 0, peak = 0, moves = 0, first = -1, second = -1;
    int last = -1, food = 0, claw = 0, item = -1, miss = 0;
    float x = 160, y = 126, vx = 0, vy = 0, t = 0, fx = 0, shield = 0, slow = 0, hold = 0;
    Actor a[10]{};
    uint8_t cards[16]{};
    uint16_t matched = 0;
};
struct LegacySaveV1 {
    uint32_t magic = SaveMagicV1, seq = 0, seed = 0x81bb74u, earned = 0, spent = 0, day = 0, coins = 0,
             pairWins = 0;
    int best[Games][Stages]{}, wins[Games]{}, combo = 0;
    uint16_t toys = 0;
    uint8_t recent[6]{}, completed[Games]{}, owned = 0, fish = 0, ach = 0, sensitivity = 1, skin = 0;
    uint8_t streak = 0, hasRound = 0;
    LegacyRoundV1 r{};
    uint32_t crc = 0;
};
static_assert(sizeof(LegacySaveV1) == LegacySaveV1Bytes, "legacy V1 park save layout");

inline bool putU8(uint8_t *b, size_t &off, size_t cap, uint8_t v) {
    if (off + 1u > cap) return false;
    b[off++] = v;
    return true;
}
inline bool putI8(uint8_t *b, size_t &off, size_t cap, int v) {
    return putU8(b, off, cap, static_cast<uint8_t>(static_cast<int8_t>(std::max(-128, std::min(127, v)))));
}
inline bool putU16(uint8_t *b, size_t &off, size_t cap, uint16_t v) {
    if (off + 2u > cap) return false;
    b[off++] = uint8_t(v & 0xffu);
    b[off++] = uint8_t((v >> 8) & 0xffu);
    return true;
}
inline bool putU32(uint8_t *b, size_t &off, size_t cap, uint32_t v) {
    if (off + 4u > cap) return false;
    b[off++] = uint8_t(v & 0xffu);
    b[off++] = uint8_t((v >> 8) & 0xffu);
    b[off++] = uint8_t((v >> 16) & 0xffu);
    b[off++] = uint8_t((v >> 24) & 0xffu);
    return true;
}
inline bool putU64(uint8_t *b, size_t &off, size_t cap, uint64_t v) {
    return putU32(b, off, cap, static_cast<uint32_t>(v & 0xffffffffULL)) &&
           putU32(b, off, cap, static_cast<uint32_t>(v >> 32));
}
inline bool putF32(uint8_t *b, size_t &off, size_t cap, float v) {
    uint32_t u = 0;
    std::memcpy(&u, &v, sizeof(u));
    return putU32(b, off, cap, u);
}
inline bool getU8(const uint8_t *b, size_t &off, size_t end, uint8_t &v) {
    if (off + 1u > end) return false;
    v = b[off++];
    return true;
}
inline bool getI8(const uint8_t *b, size_t &off, size_t end, int &v) {
    uint8_t raw = 0;
    if (!getU8(b, off, end, raw)) return false;
    v = static_cast<int>(static_cast<int8_t>(raw));
    return true;
}
inline bool getU16(const uint8_t *b, size_t &off, size_t end, uint16_t &v) {
    if (off + 2u > end) return false;
    v = uint16_t(b[off]) | (uint16_t(b[off + 1]) << 8);
    off += 2;
    return true;
}
inline bool getU32(const uint8_t *b, size_t &off, size_t end, uint32_t &v) {
    if (off + 4u > end) return false;
    v = uint32_t(b[off]) | (uint32_t(b[off + 1]) << 8) | (uint32_t(b[off + 2]) << 16) |
        (uint32_t(b[off + 3]) << 24);
    off += 4;
    return true;
}
inline bool getU64(const uint8_t *b, size_t &off, size_t end, uint64_t &v) {
    uint32_t lo = 0, hi = 0;
    if (!getU32(b, off, end, lo) || !getU32(b, off, end, hi)) return false;
    v = uint64_t(lo) | (uint64_t(hi) << 32);
    return true;
}
inline bool getF32(const uint8_t *b, size_t &off, size_t end, float &v) {
    uint32_t u = 0;
    if (!getU32(b, off, end, u)) return false;
    std::memcpy(&v, &u, sizeof(v));
    return true;
}
inline uint16_t clampU16(int v) { return static_cast<uint16_t>(std::max(0, std::min(65535, v))); }
inline int serializedActorCount(const Round &r) {
    if (r.game == Pairs || r.game == Balance || r.game == Maze) return 0;
    return std::max(0, std::min(10, r.count()));
}
// Normalize ONLY narrow legacy V1 floating-point undershoot ([-0.12f, 0.0f) -> 0.0f).
inline void normalizeLegacyTimer(float &v) {
    if (std::isfinite(v) && v < 0.f && v >= LegacyUndershootEps) v = 0.f;
}
} // namespace detail

// Explicit little-endian compact serialization (PK02 v6/v7: 235 B idle; 290..443 B with active round <= 448 B).
inline size_t encodeSave(const Save &s, uint8_t *out, size_t cap) {
    if (!out || cap < IdleEncodedSaveBytes || !s.fieldsValid()) return 0u;
    size_t off = 0;
    bool ok = true;
    ok = ok && detail::putU32(out, off, cap, SaveMagicV2);
    const bool extended = s.isolated[0] || s.isolated[1];
    ok = ok && detail::putU16(out, off, cap, extended ? SaveVersionCurrent : SaveVersionV6);
    ok = ok && detail::putU16(out, off, cap, s.hasRound ? 1u : 0u);
    ok = ok && detail::putU32(out, off, cap, s.seq);
    ok = ok && detail::putU32(out, off, cap, s.seed);
    ok = ok && detail::putU32(out, off, cap, s.earned);
    ok = ok && detail::putU32(out, off, cap, s.spent);
    ok = ok && detail::putU32(out, off, cap, s.day);
    ok = ok && detail::putU32(out, off, cap, s.coins);
    ok = ok && detail::putU32(out, off, cap, s.pairWins);
    for (int g = 0; g < Games && ok; g++)
        for (int l = 0; l < Stages && ok; l++)
            ok = detail::putU16(out, off, cap, detail::clampU16(s.best[g][l]));
    for (int g = 0; g < Games && ok; g++)
        ok = detail::putU16(out, off, cap, detail::clampU16(s.wins[g]));
    ok = ok && detail::putU16(out, off, cap, detail::clampU16(s.combo));
    ok = ok && detail::putU16(out, off, cap, s.toys);
    for (auto v : s.recent)
        ok = ok && detail::putU8(out, off, cap, v);
    for (auto v : s.completed)
        ok = ok && detail::putU8(out, off, cap, v);
    ok = ok && detail::putU8(out, off, cap, s.owned);
    ok = ok && detail::putU8(out, off, cap, s.fish);
    ok = ok && detail::putU8(out, off, cap, s.ach);
    ok = ok && detail::putU8(out, off, cap, s.sensitivity);
    ok = ok && detail::putU8(out, off, cap, s.skin);
    ok = ok && detail::putU8(out, off, cap, s.streak);
    ok = ok && detail::putU8(out, off, cap, s.hasRound ? 1u : 0u);
    // PK02 v5/v6 daily claim history (58 B in v6: Track T + Track U + Track O + dailyOriginFlags)
    ok = ok && detail::putU32(out, off, cap, s.dailyAnchorJdn);
    ok = ok && detail::putU64(out, off, cap, s.dailyMask);
    ok = ok && detail::putU32(out, off, cap, s.dailyHighJdn);
    ok = ok && detail::putU64(out, off, cap, s.dailyHighMask);
    ok = ok && detail::putU32(out, off, cap, s.dailyCutoffJdn);
    ok = ok && detail::putU8(out, off, cap, s.dailyFlags);
    auto pack = [&](uint32_t minimum, uint16_t id) {
        return extended ? (uint32_t(id) << 16) | Save::dayId(minimum) : minimum;
    };
    ok = ok && detail::putU32(out, off, cap, pack(s.dailyUntrustedMinJdn, s.isolated[0]));
    ok = ok && detail::putU32(out, off, cap, s.dailyUntrustedCutoffJdn);
    ok = ok && detail::putU32(out, off, cap, s.dailyOfflineJdn);
    ok = ok && detail::putU64(out, off, cap, s.dailyOfflineMask);
    ok = ok && detail::putU32(out, off, cap, pack(s.dailyOfflineMinJdn, s.isolated[1]));
    ok = ok && detail::putU32(out, off, cap, s.dailyOfflineCutoffJdn);
    ok = ok && detail::putU8(out, off, cap, s.dailyOriginFlags);

    if (ok && s.hasRound) {
        const auto &r = s.r;
        ok = ok && detail::putU8(out, off, cap, static_cast<uint8_t>(r.game));
        ok = ok && detail::putU8(out, off, cap, static_cast<uint8_t>(r.level));
        ok = ok && detail::putU16(out, off, cap, detail::clampU16(r.score));
        ok = ok && detail::putU8(out, off, cap, static_cast<uint8_t>(std::max(0, std::min(10, r.hp))));
        ok = ok && detail::putU16(out, off, cap, detail::clampU16(r.combo));
        ok = ok && detail::putU16(out, off, cap, detail::clampU16(r.moves));
        ok = ok && detail::putI8(out, off, cap, r.first);
        ok = ok && detail::putI8(out, off, cap, r.second);
        ok = ok && detail::putI8(out, off, cap, r.last);
        ok = ok && detail::putU8(out, off, cap, static_cast<uint8_t>(r.food));
        ok = ok && detail::putU8(out, off, cap, static_cast<uint8_t>(r.claw));
        ok = ok && detail::putI8(out, off, cap, r.item);
        ok = ok && detail::putU8(out, off, cap, static_cast<uint8_t>(std::max(0, std::min(255, r.miss))));
        ok = ok && detail::putU16(out, off, cap, r.matched);
        ok = ok && detail::putF32(out, off, cap, r.x);
        ok = ok && detail::putF32(out, off, cap, r.y);
        ok = ok && detail::putF32(out, off, cap, r.vx);
        ok = ok && detail::putF32(out, off, cap, r.vy);
        ok = ok && detail::putF32(out, off, cap, r.t);
        ok = ok && detail::putF32(out, off, cap, r.fx);
        ok = ok && detail::putF32(out, off, cap, r.shield);
        ok = ok && detail::putF32(out, off, cap, r.slow);
        ok = ok && detail::putF32(out, off, cap, r.hold);
        const int ac = detail::serializedActorCount(r);
        ok = ok && detail::putU8(out, off, cap, static_cast<uint8_t>(ac));
        for (int i = 0; i < ac && ok; i++) {
            ok = ok && detail::putF32(out, off, cap, r.a[i].x);
            ok = ok && detail::putF32(out, off, cap, r.a[i].y);
            ok = ok && detail::putF32(out, off, cap, r.a[i].v);
            ok = ok && detail::putF32(out, off, cap, r.a[i].phase);
            ok = ok && detail::putI8(out, off, cap, r.a[i].kind);
        }
        if (ok && r.game == Pairs) {
            for (auto c : r.cards)
                ok = ok && detail::putU8(out, off, cap, c);
        }
    }
    const uint32_t crc = ok ? crc32Bytes(out, off) : 0u;
    ok = ok && detail::putU32(out, off, cap, crc);
    return ok ? off : 0u;
}

// Independent legacy 600 B V1 migration: verifies raw CRC BEFORE normalizing narrow
// floating-point timer undershoot; preserves long-term growth if active round is invalid.
inline bool migrateLegacyV1(const uint8_t *in, size_t len, Save *out, DecodeMeta *meta) {
    if (!in || len != LegacySaveV1Bytes) return false;
    detail::LegacySaveV1 v1{};
    std::memcpy(&v1, in, sizeof(v1));
    if (v1.magic != SaveMagicV1) return false;
    const uint32_t expected = crc32Bytes(in, offsetof(detail::LegacySaveV1, crc));
    if (v1.crc != expected) return false;

    Save parsed{};
    parsed.magic = SaveMagicV2;
    parsed.seq = v1.seq;
    parsed.seed = v1.seed ? v1.seed : 0x81bb74u;
    parsed.earned = v1.earned;
    parsed.spent = v1.spent;
    parsed.day = v1.day;
    parsed.coins = v1.coins;
    parsed.pairWins = v1.pairWins;
    std::memcpy(parsed.best, v1.best, sizeof(parsed.best));
    std::memcpy(parsed.wins, v1.wins, sizeof(parsed.wins));
    parsed.combo = v1.combo;
    parsed.toys = v1.toys;
    std::memcpy(parsed.recent, v1.recent, sizeof(parsed.recent));
    std::memcpy(parsed.completed, v1.completed, sizeof(parsed.completed));
    parsed.owned = v1.owned;
    parsed.fish = v1.fish;
    parsed.ach = v1.ach;
    parsed.sensitivity = v1.sensitivity;
    parsed.skin = v1.skin;
    parsed.streak = v1.streak;
    parsed.hasRound = v1.hasRound;
    parsed.seedDailyHistoryFromLegacyDay();
    if (!parsed.coreValid()) return false;

    bool droppedRound = false;
    if (parsed.hasRound) {
        parsed.r.game = v1.r.game;
        parsed.r.level = v1.r.level;
        parsed.r.score = v1.r.score;
        parsed.r.hp = v1.r.hp;
        parsed.r.combo = v1.r.combo;
        parsed.r.moves = v1.r.moves;
        parsed.r.first = v1.r.first;
        parsed.r.second = v1.r.second;
        parsed.r.last = v1.r.last;
        parsed.r.food = v1.r.food;
        parsed.r.claw = v1.r.claw;
        parsed.r.item = v1.r.item;
        parsed.r.miss = v1.r.miss;
        parsed.r.x = v1.r.x;
        parsed.r.y = v1.r.y;
        parsed.r.vx = v1.r.vx;
        parsed.r.vy = v1.r.vy;
        parsed.r.t = v1.r.t;
        parsed.r.fx = v1.r.fx;
        parsed.r.shield = v1.r.shield;
        parsed.r.slow = v1.r.slow;
        parsed.r.hold = v1.r.hold;
        std::memcpy(parsed.r.a, v1.r.a, sizeof(parsed.r.a));
        std::memcpy(parsed.r.cards, v1.r.cards, sizeof(parsed.r.cards));
        parsed.r.matched = v1.r.matched;
        // Normalize ONLY narrow known legacy V1 countdown undershoot ([-0.12f, 0.0f)).
        detail::normalizeLegacyTimer(parsed.r.hold);
        detail::normalizeLegacyTimer(parsed.r.fx);
        detail::normalizeLegacyTimer(parsed.r.shield);
        detail::normalizeLegacyTimer(parsed.r.slow);
        detail::normalizeLegacyTimer(parsed.r.t);
        if (parsed.r.game == Pairs && std::isfinite(parsed.r.t) && parsed.r.t > MaxRoundTimerSec)
            parsed.r.t = MaxRoundTimerSec;
        // B17: Narrow legacy V1 Maze L1-L5 compatibility — earlier builds set hold=1 near (221,199).
        if (parsed.r.game == Maze && parsed.r.level >= 0 && parsed.r.level < 5 && parsed.r.hold == 1.f)
            parsed.r.hold = 0.f;
        if (!parsed.roundValid()) {
            parsed.hasRound = 0;
            parsed.r = Round{};
            droppedRound = true;
        }
    }
    if (meta) {
        meta->migratedFromLegacyV1 = true;
        meta->roundDropped = droppedRound;
        meta->formatVersion = 1u;
        meta->seq = parsed.seq;
    }
    if (out) *out = parsed;
    return true;
}

// Validate and optionally decode PK02 v7, v6, v5, v4, v3, v2, or legacy 600 B V1 save.
inline bool decodeSave(const uint8_t *in, size_t len, Save *out, DecodeMeta *meta = nullptr) {
    if (meta) *meta = DecodeMeta{};
    if (!in || len < 8u) return false;
    size_t off = 0;
    uint32_t magic = 0;
    if (!detail::getU32(in, off, len, magic)) return false;
    if (magic == SaveMagicV2) {
        uint16_t ver = 0, flags = 0;
        if (!detail::getU16(in, off, len, ver) || !detail::getU16(in, off, len, flags)) return false;
        if (meta) meta->formatVersion = ver;
        if (ver > SaveVersionCurrent) {
            if (meta) meta->isFutureVersion = true;
            return false;
        }
        const size_t minLen = (ver == SaveVersionV2)   ? 177u
                              : (ver == SaveVersionV3) ? 201u
                              : (ver == SaveVersionV4) ? 206u
                              : (ver == SaveVersionV5) ? 214u
                                                       : IdleEncodedSaveBytes;
        if ((ver < SaveVersionV2 || ver > SaveVersionCurrent) || len < minLen || len > MaxEncodedSaveBytes) return false;
        const size_t bodyLen = len - 4u;
        size_t crcOff = bodyLen;
        uint32_t storedCrc = 0;
        if (!detail::getU32(in, crcOff, len, storedCrc)) return false;
        if (storedCrc != crc32Bytes(in, bodyLen)) return false;

        Save parsed{};
        parsed.magic = SaveMagicV2;
        bool ok = true;
        ok = ok && detail::getU32(in, off, bodyLen, parsed.seq);
        ok = ok && detail::getU32(in, off, bodyLen, parsed.seed);
        ok = ok && detail::getU32(in, off, bodyLen, parsed.earned);
        ok = ok && detail::getU32(in, off, bodyLen, parsed.spent);
        ok = ok && detail::getU32(in, off, bodyLen, parsed.day);
        ok = ok && detail::getU32(in, off, bodyLen, parsed.coins);
        ok = ok && detail::getU32(in, off, bodyLen, parsed.pairWins);
        for (int g = 0; g < Games && ok; g++)
            for (int l = 0; l < Stages && ok; l++) {
                uint16_t v = 0;
                ok = detail::getU16(in, off, bodyLen, v);
                parsed.best[g][l] = v;
            }
        for (int g = 0; g < Games && ok; g++) {
            uint16_t v = 0;
            ok = detail::getU16(in, off, bodyLen, v);
            parsed.wins[g] = v;
        }
        uint16_t combo16 = 0;
        ok = ok && detail::getU16(in, off, bodyLen, combo16);
        parsed.combo = combo16;
        ok = ok && detail::getU16(in, off, bodyLen, parsed.toys);
        for (auto &v : parsed.recent)
            ok = ok && detail::getU8(in, off, bodyLen, v);
        for (auto &v : parsed.completed)
            ok = ok && detail::getU8(in, off, bodyLen, v);
        ok = ok && detail::getU8(in, off, bodyLen, parsed.owned);
        ok = ok && detail::getU8(in, off, bodyLen, parsed.fish);
        ok = ok && detail::getU8(in, off, bodyLen, parsed.ach);
        ok = ok && detail::getU8(in, off, bodyLen, parsed.sensitivity);
        ok = ok && detail::getU8(in, off, bodyLen, parsed.skin);
        ok = ok && detail::getU8(in, off, bodyLen, parsed.streak);
        ok = ok && detail::getU8(in, off, bodyLen, parsed.hasRound);
        if (!ok || (flags & 1u) != (parsed.hasRound ? 1u : 0u)) return false;

        if (ver >= SaveVersionV6) {
            ok = ok && detail::getU32(in, off, bodyLen, parsed.dailyAnchorJdn);
            ok = ok && detail::getU64(in, off, bodyLen, parsed.dailyMask);
            ok = ok && detail::getU32(in, off, bodyLen, parsed.dailyHighJdn);
            ok = ok && detail::getU64(in, off, bodyLen, parsed.dailyHighMask);
            ok = ok && detail::getU32(in, off, bodyLen, parsed.dailyCutoffJdn);
            ok = ok && detail::getU8(in, off, bodyLen, parsed.dailyFlags);
            ok = ok && detail::getU32(in, off, bodyLen, parsed.dailyUntrustedMinJdn);
            ok = ok && detail::getU32(in, off, bodyLen, parsed.dailyUntrustedCutoffJdn);
            ok = ok && detail::getU32(in, off, bodyLen, parsed.dailyOfflineJdn);
            ok = ok && detail::getU64(in, off, bodyLen, parsed.dailyOfflineMask);
            ok = ok && detail::getU32(in, off, bodyLen, parsed.dailyOfflineMinJdn);
            ok = ok && detail::getU32(in, off, bodyLen, parsed.dailyOfflineCutoffJdn);
            ok = ok && detail::getU8(in, off, bodyLen, parsed.dailyOriginFlags);
            if (ok && ver >= 7u) {
                auto unpack = [](uint32_t &minimum, uint16_t &id) {
                    id = uint16_t(minimum >> 16);
                    minimum = Save::isolatedDay(uint16_t(minimum));
                };
                unpack(parsed.dailyUntrustedMinJdn, parsed.isolated[0]);
                unpack(parsed.dailyOfflineMinJdn, parsed.isolated[1]);
            }
            if (!ok) return false;
        } else if (ver == SaveVersionV5) {
            // B19: PK02 v5 did not store explicit migration origin -> decode conservatively with
            // dailyOriginFlags = 0 (never guess v4 origin from date values!).
            ok = ok && detail::getU32(in, off, bodyLen, parsed.dailyAnchorJdn);
            ok = ok && detail::getU64(in, off, bodyLen, parsed.dailyMask);
            ok = ok && detail::getU32(in, off, bodyLen, parsed.dailyHighJdn);
            ok = ok && detail::getU64(in, off, bodyLen, parsed.dailyHighMask);
            ok = ok && detail::getU32(in, off, bodyLen, parsed.dailyCutoffJdn);
            ok = ok && detail::getU8(in, off, bodyLen, parsed.dailyFlags);
            ok = ok && detail::getU32(in, off, bodyLen, parsed.dailyUntrustedMinJdn);
            ok = ok && detail::getU32(in, off, bodyLen, parsed.dailyUntrustedCutoffJdn);
            parsed.dailyOfflineJdn = 0u;
            parsed.dailyOfflineMask = 0ULL;
            parsed.dailyOfflineMinJdn = 0u;
            parsed.dailyOfflineCutoffJdn = 0u;
            parsed.dailyOriginFlags = 0u;
            if (!ok) return false;
            if (meta) meta->migratedFromOlderV2Family = true;
        } else if (ver == SaveVersionV4) {
            uint32_t v4Anchor = 0, v4High = 0, v4Cutoff = 0;
            uint64_t v4Mask = 0, v4HighMask = 0;
            uint8_t v4Flags = 0;
            ok = ok && detail::getU32(in, off, bodyLen, v4Anchor);
            ok = ok && detail::getU64(in, off, bodyLen, v4Mask);
            ok = ok && detail::getU32(in, off, bodyLen, v4High);
            ok = ok && detail::getU64(in, off, bodyLen, v4HighMask);
            ok = ok && detail::getU32(in, off, bodyLen, v4Cutoff);
            ok = ok && detail::getU8(in, off, bodyLen, v4Flags);
            if (!ok || v4Flags > 1u) return false;
            // Reject structurally malformed v4 daily history before normalizing into v5 tracks.
            if (v4Anchor == 0u && (v4Mask != 0ULL || v4Cutoff != 0u || parsed.day != 0u)) return false;
            if (v4Anchor != 0u && (!validJdn(v4Anchor) || v4Mask == 0ULL)) return false;
            if (v4High == 0u && v4HighMask != 0ULL) return false;
            if (v4High != 0u && (!validJdn(v4High) || v4HighMask == 0ULL)) return false;
            if (v4Cutoff != 0u && (!validJdn(v4Cutoff) || v4Cutoff > v4Anchor)) return false;
            if ((v4Flags & 1u) == 0u) {
                // B15: Offline/untrusted v4 save -> fold both v4 windows (v4Anchor + optional v4High)
                // into Track U and preserve v4's `<= v4Cutoff` historical protection via the v4 epoch floor
                // (2024-01-01 .. dailyUntrustedCutoffJdn). If the migrated v4 cutoff is clearly far-future
                // polluted (>365d ahead of first authoritative NTP sync), Park performs a single explicit,
                // persisted timeline rescue on that first NTP sync without losing cutoff-day protection.
                parsed.dailyAnchorJdn = 0u;
                parsed.dailyMask = 0ULL;
                parsed.dailyCutoffJdn = 0u;
                parsed.dailyFlags = 0u;
                uint32_t uHigh = v4Anchor;
                uint64_t uMask = v4Mask;
                uint32_t uCut = v4Cutoff;
                if (v4High != 0u && v4HighMask != 0ULL) {
                    const uint32_t mergedHigh = std::max(uHigh, v4High);
                    uint64_t mergedMask = 0ULL;
                    auto foldWin = [&](uint32_t anc, uint64_t msk) {
                        if (anc == 0u || msk == 0ULL) return;
                        for (uint32_t k = 0; k < 64u; k++) {
                            if (((msk >> k) & 1ULL) == 0ULL) continue;
                            const uint32_t bitJ = anc - k;
                            const uint32_t age = mergedHigh - bitJ;
                            if (age < 64u) mergedMask |= (1ULL << age);
                            else if (bitJ > uCut) uCut = bitJ;
                        }
                    };
                    foldWin(uHigh, uMask);
                    foldWin(v4High, v4HighMask);
                    uHigh = mergedHigh;
                    uMask = mergedMask;
                }
                parsed.dailyHighJdn = uHigh;
                parsed.dailyHighMask = uMask;
                parsed.dailyUntrustedCutoffJdn = uCut;
                parsed.dailyUntrustedMinJdn =
                    (uCut != 0u) ? dateCodeToJdn(20240101u) : Save::earliestSetBitJdn(uHigh, uMask);
                // B19: Mark explicit persisted migration origin ONLY for offline v4 with cutoff.
                parsed.dailyOriginFlags = (uCut != 0u) ? DailyOriginLegacyV4Cutoff : 0u;
            } else {
                // Trusted v4 save: preserve Track T conservatively to prevent repeat claims; isolate future high window
                // and fold any older high window bits into Track T so zero historical claims are lost.
                parsed.dailyAnchorJdn = v4Anchor;
                parsed.dailyMask = v4Mask;
                parsed.dailyCutoffJdn = v4Cutoff;
                parsed.dailyFlags = 1u;
                if (v4High > v4Anchor && v4HighMask != 0ULL) {
                    parsed.dailyHighJdn = v4High;
                    parsed.dailyHighMask = v4HighMask;
                    parsed.dailyUntrustedMinJdn = Save::earliestSetBitJdn(v4High, v4HighMask);
                    parsed.dailyUntrustedCutoffJdn = 0u;
                } else {
                    if (v4High != 0u && v4HighMask != 0ULL && v4Anchor != 0u) {
                        for (uint32_t k = 0; k < 64u; k++) {
                            if (((v4HighMask >> k) & 1ULL) == 0ULL) continue;
                            const uint32_t bitJ = v4High - k;
                            const uint32_t age = v4Anchor - bitJ;
                            if (age < 64u) parsed.dailyMask |= (1ULL << age);
                            else if (bitJ > parsed.dailyCutoffJdn) parsed.dailyCutoffJdn = bitJ;
                        }
                    }
                    parsed.dailyHighJdn = 0u;
                    parsed.dailyHighMask = 0ULL;
                    parsed.dailyUntrustedMinJdn = 0u;
                    parsed.dailyUntrustedCutoffJdn = 0u;
                }
            }
            if (meta) meta->migratedFromOlderV2Family = true;
        } else if (ver == SaveVersionV3) {
            uint32_t v3Anchor = 0, v3High = 0;
            uint64_t v3Mask = 0, v3HighMask = 0;
            ok = ok && detail::getU32(in, off, bodyLen, v3Anchor);
            ok = ok && detail::getU64(in, off, bodyLen, v3Mask);
            ok = ok && detail::getU32(in, off, bodyLen, v3High);
            ok = ok && detail::getU64(in, off, bodyLen, v3HighMask);
            if (!ok) return false;
            if (v3Anchor == 0u && (v3Mask != 0ULL || parsed.day != 0u)) return false;
            if (v3Anchor != 0u && (!validJdn(v3Anchor) || v3Mask == 0ULL)) return false;
            if (v3High == 0u && v3HighMask != 0ULL) return false;
            if (v3High != 0u && (!validJdn(v3High) || v3HighMask == 0ULL)) return false;
            if (v3Anchor != 0u && v3High > v3Anchor && v3HighMask != 0ULL) {
                parsed.dailyAnchorJdn = v3Anchor;
                parsed.dailyMask = v3Mask;
                parsed.dailyCutoffJdn = 0u;
                parsed.dailyFlags = 1u;
                parsed.dailyHighJdn = v3High;
                parsed.dailyHighMask = v3HighMask;
                parsed.dailyUntrustedMinJdn = Save::earliestSetBitJdn(v3High, v3HighMask);
                parsed.dailyUntrustedCutoffJdn = 0u;
            } else {
                parsed.dailyAnchorJdn = 0u;
                parsed.dailyMask = 0ULL;
                parsed.dailyCutoffJdn = 0u;
                parsed.dailyFlags = 0u;
                parsed.dailyHighJdn = v3Anchor;
                parsed.dailyHighMask = v3Mask;
                parsed.dailyUntrustedMinJdn = Save::earliestSetBitJdn(v3Anchor, v3Mask);
                parsed.dailyUntrustedCutoffJdn = 0u;
            }
            if (meta) meta->migratedFromOlderV2Family = true;
        } else {
            parsed.seedDailyHistoryFromLegacyDay();
            if (meta) meta->migratedFromOlderV2Family = true;
        }

        if (!parsed.coreValid()) return false;

        bool droppedRound = false;
        if (parsed.hasRound) {
            auto &r = parsed.r;
            uint8_t rawGame = 0, rawLevel = 0, rawHp = 0, rawFood = 0, rawClaw = 0, rawMiss = 0, ac = 0;
            uint16_t rawScore = 0, rawCombo = 0, rawMoves = 0;
            ok = ok && detail::getU8(in, off, bodyLen, rawGame);
            ok = ok && detail::getU8(in, off, bodyLen, rawLevel);
            ok = ok && detail::getU16(in, off, bodyLen, rawScore);
            ok = ok && detail::getU8(in, off, bodyLen, rawHp);
            ok = ok && detail::getU16(in, off, bodyLen, rawCombo);
            ok = ok && detail::getU16(in, off, bodyLen, rawMoves);
            ok = ok && detail::getI8(in, off, bodyLen, r.first);
            ok = ok && detail::getI8(in, off, bodyLen, r.second);
            ok = ok && detail::getI8(in, off, bodyLen, r.last);
            ok = ok && detail::getU8(in, off, bodyLen, rawFood);
            ok = ok && detail::getU8(in, off, bodyLen, rawClaw);
            ok = ok && detail::getI8(in, off, bodyLen, r.item);
            ok = ok && detail::getU8(in, off, bodyLen, rawMiss);
            ok = ok && detail::getU16(in, off, bodyLen, r.matched);
            ok = ok && detail::getF32(in, off, bodyLen, r.x);
            ok = ok && detail::getF32(in, off, bodyLen, r.y);
            ok = ok && detail::getF32(in, off, bodyLen, r.vx);
            ok = ok && detail::getF32(in, off, bodyLen, r.vy);
            ok = ok && detail::getF32(in, off, bodyLen, r.t);
            ok = ok && detail::getF32(in, off, bodyLen, r.fx);
            ok = ok && detail::getF32(in, off, bodyLen, r.shield);
            ok = ok && detail::getF32(in, off, bodyLen, r.slow);
            ok = ok && detail::getF32(in, off, bodyLen, r.hold);
            ok = ok && detail::getU8(in, off, bodyLen, ac);
            if (!ok || ac > 10u) return false;
            r.game = rawGame < Games ? static_cast<Game>(rawGame) : Games;
            r.level = rawLevel;
            r.score = rawScore;
            r.hp = rawHp;
            r.combo = rawCombo;
            r.moves = rawMoves;
            r.food = rawFood;
            r.claw = rawClaw;
            r.miss = rawMiss;
            for (int i = 0; i < ac && ok; i++) {
                ok = ok && detail::getF32(in, off, bodyLen, r.a[i].x);
                ok = ok && detail::getF32(in, off, bodyLen, r.a[i].y);
                ok = ok && detail::getF32(in, off, bodyLen, r.a[i].v);
                ok = ok && detail::getF32(in, off, bodyLen, r.a[i].phase);
                ok = ok && detail::getI8(in, off, bodyLen, r.a[i].kind);
            }
            if (ok && rawGame == Pairs) {
                for (auto &c : r.cards)
                    ok = ok && detail::getU8(in, off, bodyLen, c);
            }
            if (!ok || off != bodyLen) return false;
            // B17: Narrow legacy V2/V3/V4 Maze L1-L5 compatibility AFTER raw CRC check, BEFORE roundValid().
            if (ver < SaveVersionV5 && r.game == Maze && r.level >= 0 && r.level < 5 && r.hold == 1.f) {
                r.hold = 0.f;
            }
            const bool countOk = (r.game < Games && r.level >= 0 && r.level < Stages) &&
                                 (ac == uint8_t(detail::serializedActorCount(r)));
            if (!countOk || !parsed.roundValid()) {
                parsed.hasRound = 0;
                parsed.r = Round{};
                droppedRound = true;
            }
        } else if (off != bodyLen) {
            return false;
        }
        parsed.crc = storedCrc;
        if (meta) {
            meta->seq = parsed.seq;
            meta->roundDropped = droppedRound;
        }
        if (out) *out = parsed;
        return true;
    }
    if (magic == SaveMagicV1 && len == LegacySaveV1Bytes) {
        return migrateLegacyV1(in, len, out, meta);
    }
    return false;
}

// Lightweight date-refresh poller (shared by desktop simulator and unit tests).
struct DateRefreshPoller {
    bool initialized = false;
    uint32_t lastCheckMs = 0;
    uint32_t intervalMs = 30000u;

    template <class GetDateCode>
    bool poll(uint32_t nowMs, bool force, GetDateCode getDate, uint32_t &outDateCode) {
        if (!force && initialized && uint32_t(nowMs - lastCheckMs) < intervalMs) return false;
        initialized = true;
        lastCheckMs = nowMs;
        const uint32_t d = getDate();
        if (d != outDateCode) {
            outDateCode = d;
            return true;
        }
        return false;
    }
};

struct Tilt {
    static constexpr float ShortGlitchHoldSec = 0.090f;
    static constexpr float LongOutageSec = 0.500f;
    float rx = 0, ry = 0, rz = 0, fx = 0, fy = 0;
    float sumX = 0, sumY = 0, sumZ = 0, calWait = 0, failElapsed = 0;
    uint8_t calSamples = 0;
    bool ready = false, unavailable = false;

    // Explicit full calibration reset (manual recalibrate, start/resume/pause, axis change, long sleep wake).
    void resetCalibration() { *this = Tilt{}; }
    void reset() { resetCalibration(); }

    // Clear smoothed steering output while preserving established rx/ry/rz zero point.
    void clearOutput() {
        fx = 0.f;
        fy = 0.f;
    }

    // B12: Time-based degradation on IMU sample failure / corrupt norm / NaN.
    // NEVER wipes rx/ry/rz calibration or pollutes calibration averages!
    void clearPendingSamples() {
        sumX = sumY = sumZ = 0.f;
        calSamples = 0;
    }
    void invalidateSample(float dt, uint32_t outageMs = 0) {
        if (!ready) clearPendingSamples();
        const float safeDt = (std::isfinite(dt) && dt > 0.f) ? std::min(0.1f, dt) : 0.016f;
        failElapsed = std::min(10.f, outageMs ? float(outageMs) * .001f : failElapsed + safeDt);
        if (failElapsed >= LongOutageSec) {
            unavailable = true;
            fx = 0.f;
            fy = 0.f;
        } else if (failElapsed <= ShortGlitchHoldSec) {
            const float decay = expf(-safeDt * 2.5f);
            fx *= decay;
            fy *= decay;
        } else {
            const float decay = expf(-safeDt * 9.0f);
            fx *= decay;
            fy *= decay;
            if (fabsf(fx) < .01f) fx = 0.f;
            if (fabsf(fy) < .01f) fy = 0.f;
        }
    }

    // Returns true iff the sample was physically valid and accepted.
    bool update(float x, float y, float z, float rate, float dt, int sensitivity, bool touchHeld = false) {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !std::isfinite(rate) ||
            !std::isfinite(dt) || dt <= 0.f) {
            invalidateSample(dt);
            return false;
        }
        dt = std::min(0.1f, dt);
        float norm = sqrtf(x * x + y * y + z * z);
        if (!(norm > .72f && norm < 1.28f)) {
            invalidateSample(dt);
            return false;
        }
        failElapsed = 0.f;
        unavailable = false;
        x /= norm;
        y /= norm;
        z /= norm;
        if (!ready) {
            if (touchHeld) {
                clearPendingSamples();
                unavailable = false;
                return false;
            }
            calWait += dt;
            if (fabsf(rate) >= 15.f) {
                clearPendingSamples();
            } else {
                if (calSamples) {
                    const float dx = x - sumX / calSamples, dy = y - sumY / calSamples, dz = z - sumZ / calSamples;
                    if (dx * dx + dy * dy + dz * dz > .05f * .05f) clearPendingSamples();
                }
                sumX += x;
                sumY += y;
                sumZ += z;
                ++calSamples;
            }
            if (calSamples < 5) {
                unavailable = calWait >= .85f;
                return false;
            }
            float ax = sumX / calSamples, ay = sumY / calSamples, az = sumZ / calSamples;
            float an = sqrtf(ax * ax + ay * ay + az * az);
            if (an > .1f) {
                rx = ax / an;
                ry = ay / an;
                rz = az / an;
            } else {
                rx = x;
                ry = y;
                rz = z;
            }
            ready = true;
            return true;
        }
        float vertical = ry * ry + rz * rz;
        float pitch = vertical > .15f ? (ry * z - rz * y) / sqrtf(vertical) : y - ry;
        auto filter = [&](float v, float &out) {
            float a = limit((fabsf(v) - .047f) * (2.6f + 1.45f * sensitivity), 0, 1);
            float alpha = 1 - expf(-dt * (10 + limit(rate / 12, 0, 10)));
            out += (copysignf(a, v) - out) * alpha;
            if (a == 0 && fabsf(out) < .01f) out = 0;
        };
        filter(x - rx, fx);
        filter(pitch, fy);
        return true;
    }
};

struct Park {
    enum class PopFxKind : uint8_t { None = 0, Plus1, Plus2, Plus5, GrowUp, NewToy, Missed, DoorOpen, Ring };
    struct PopFx {
        PopFxKind kind = PopFxKind::None;
        float x = 0.f, y = 0.f, age = 0.f, dur = 0.f;
        uint16_t color = 0u;
    };
    static constexpr int MaxPopFx = 8;

    Save data{};
    Tilt tilt{};
    Page page = Closed, back = Lobby;
    NoticeKind noticeKind = NoticeNone;
    UnlockBanner unlockBanner = BannerNone;
    ParkLoadStatus loadStatus = ParkLoadStatus::Empty;
    ParkSaveError lastSaveError = ParkSaveError::None;
    TimeSource timeSource = TimeSource::Invalid;
    int selected = 0, pending = 0, tx = 0, ty = 0, pressX = 0, pressY = 0, reward = 0, newFish = -1;
    int8_t lastValidSlot = -1;
    SoundEvent pendingSound = SoundEvent::None;
    PopFx popFx[MaxPopFx]{};
    uint8_t rewardFirst = 0, rewardReplay = 0, rewardStreak = 0, rewardDaily = 0, rewardAch = 0;
    int8_t shopInspect = -1, cabinetInspect = -1, lastClawToy = -1;
    bool held = false, waitForRelease = false, steer = false, feedTapCandidate = false, won = false,
         dirty = false, settingOnlyDirty = false, saveError = false, saveReadOnly = false,
         loadRetryNeeded = false, migrationPending = false, roundRecoveredDropped = false,
         imu = false, goalDaily = false, resultNewBest = false, purpleThemeOff = false,
         purpleThemeDirty = false, universalFoodOff = false, universalFoodDirty = false,
         pendingTankTreat = false, clawLastNew = false, clawLastMissed = false, lastClawToyNew = false,
         feedBarrierHit = false, mazePortalShield = false, mazeIntroDone = false;
    float clock = 0, checkpoint = 0, notice = 0, holdAge = 0, imuFailHint = 0, damageFlash = 0, clawOpenAnim = 1.f;
    uint32_t today = 0;
    uint16_t detectedFutureVersion = 0;
    size_t detectedOversizedBytes = 0;
    unsigned equipAfterSave = 0;

    bool purpleThemeActive() const { return (data.owned & 8u) != 0u && !purpleThemeOff; }
    bool universalFoodActive() const { return (data.owned & 2u) != 0u && !universalFoodOff; }
    bool consumeTankTreat() {
        const bool v = pendingTankTreat;
        pendingTankTreat = false;
        return v;
    }
    bool refundTankTreat() {
        if (!pendingTankTreat) return false;
        pendingTankTreat = false;
        if (!saveReadOnly && data.spent >= 5u) {
            data.spent -= 5u;
            mark();
        }
        return true;
    }
    void clearPopFx() {
        for (auto &fx : popFx) fx = {};
    }
    void spawnPopFx(PopFxKind kind, float x, float y, uint16_t color, float dur = 0.70f) {
        if (kind == PopFxKind::None || dur <= 0.f) return;
        int slot = -1;
        float oldestAge = -1.f;
        for (int i = 0; i < MaxPopFx; ++i) {
            if (popFx[i].kind == PopFxKind::None) {
                slot = i;
                break;
            }
            if (popFx[i].age > oldestAge) {
                oldestAge = popFx[i].age;
                slot = i;
            }
        }
        if (slot >= 0) popFx[slot] = {kind, x, y, 0.f, dur, color};
    }

    bool active() const { return page != Closed; }
    bool playing() const { return page == Play; }
    bool motionGame() const { return playing() && data.r.game != Pairs && data.r.game != Claw; }
    bool isReadOnly() const { return saveReadOnly; }
    bool needsTouchRelease() const { return held || waitForRelease; }
    bool hasPermanentSaveError() const {
        return saveError &&
               (lastSaveError == ParkSaveError::EncodeInvalid || lastSaveError == ParkSaveError::BufferTooSmall);
    }
    bool canRecoverByDroppingRound() const {
        return saveError && lastSaveError == ParkSaveError::EncodeInvalid && data.hasRound && !data.roundValid() &&
               data.coreValid();
    }
    bool recoverInvalidRound() {
        if (saveReadOnly || !canRecoverByDroppingRound()) return false;
        data.hasRound = 0;
        data.r = Round{};
        saveError = false;
        lastSaveError = ParkSaveError::None;
        page = Lobby;
        armReleaseGuard();
        tilt.reset();
        showNotice(NoticePartialRecovery, 2.5f);
        mark();
        return true;
    }

    void armReleaseGuard() {
        waitForRelease = true;
        steer = false;
        feedTapCandidate = false;
        holdAge = 0;
    }
    void requireReleaseIfHeld() {
        if (held) waitForRelease = true;
        steer = false;
        feedTapCandidate = false;
        holdAge = 0;
    }

    static int dayIndex(uint32_t yyyymmdd) {
        const uint32_t j = dateCodeToJdn(yyyymmdd);
        return j ? int(j) : int(yyyymmdd);
    }
    void setDate(uint32_t yyyymmdd, TimeSource src) {
        if (validDateCode(yyyymmdd) && src != TimeSource::Invalid) {
            today = yyyymmdd;
            timeSource = src;
            if (!saveReadOnly && isTrustedAuthority(src)) {
                const uint32_t j = dateCodeToJdn(today);
                // Correct future offline progress even if no new challenge is played today.
                if (data.dailyOfflineJdn > j || (!data.dailyAnchorJdn && data.dailyHighJdn > j)) {
                    reconcileTrustedDate(j, false);
                    mark();
                }
            }
        } else {
            today = 0u;
            timeSource = TimeSource::Invalid;
        }
    }
    void setDate(uint32_t yyyymmdd, bool trustedSource = false) {
        setDate(yyyymmdd, trustedSource ? TimeSource::NetworkTrusted : TimeSource::RtcUncalibrated);
    }
    int daily() const { return today ? ((dayIndex(today) % 3) + 3) % 3 : 0; }

    static bool isBitSetInWindow(uint32_t jdn, uint32_t anchor, uint64_t mask) {
        if (anchor == 0u || jdn > anchor) return false;
        const uint32_t age = anchor - jdn;
        return age < 64u && (((mask >> age) & 1ULL) != 0ULL);
    }
    static void advanceWindowWithCutoff(uint32_t jdn, uint32_t &anchor, uint64_t &mask, uint32_t &cutoff,
                                        bool updateCutoff, bool claim = true) {
        const uint64_t bit = claim ? 1ULL : 0ULL;
        if (anchor == 0u) {
            anchor = jdn;
            mask = bit;
            return;
        }
        if (jdn > anchor) {
            const uint32_t shift = jdn - anchor;
            if (updateCutoff) {
                const uint32_t startK = (shift >= 64u) ? 0u : (64u - shift);
                for (uint32_t k = startK; k < 64u; k++) {
                    if ((mask >> k) & 1ULL) {
                        const uint32_t expiredJdn = anchor - k;
                        if (expiredJdn > cutoff) cutoff = expiredJdn;
                        break;
                    }
                }
            }
            mask = (shift >= 64u) ? bit : ((mask << shift) | bit);
            anchor = jdn;
        } else {
            const uint32_t age = anchor - jdn;
            if (age < 64u) mask |= (bit << age);
        }
    }

    // B19: Explicit migration-origin check (NEVER inferred from date values such as 2024-01-01!).
    // Triggers at most once on a save explicitly migrated from offline PK02 v4 with a far-future cutoff.
    bool isLegacyCutoffFuturePolluted(uint32_t j) const {
        return ((data.dailyOriginFlags & DailyOriginLegacyV4Cutoff) != 0u) &&
               data.dailyAnchorJdn == 0u &&
               data.dailyUntrustedCutoffJdn != 0u &&
               data.dailyUntrustedCutoffJdn > j + 365u;
    }

    void pruneIsolatedCoveredBy(uint32_t minJ, uint32_t cutJ) {
        if (!cutJ) return;
        for (auto &id : data.isolated) {
            const uint32_t d = Save::isolatedDay(id);
            if (d && d >= minJ && d <= cutJ) id = 0u;
        }
    }

    void expireOfflineDay(uint32_t j, uint32_t high, uint32_t &minJ, uint32_t &cutJ) {
        if (data.hasIsolated(j) || (cutJ && j >= minJ && j <= cutJ)) return;
        if (!cutJ) {
            minJ = j;
            cutJ = j;
            return;
        }
        if (j == cutJ + 1u || j + 1u == minJ) {
            minJ = std::min(minJ, j);
            cutJ = std::max(cutJ, j);
            pruneIsolatedCoveredBy(minJ, cutJ);
            return;
        }
        for (auto &id : data.isolated) {
            if (id) continue;
            id = Save::dayId(j);
            return;
        }
        // When isolated slots are full, prefer absorbing an in-track isolated day that yields a
        // strictly narrower sealed span (putting the newer expired day into the freed slot) so we
        // minimize sealing across unplayed dates while preserving every historical claim.
        auto spanWith = [&](uint32_t d) -> uint32_t {
            const uint32_t lo = std::min(minJ, d);
            const uint32_t hi = std::max(cutJ, d);
            return hi - lo;
        };
        int bestIdx = -1;
        uint32_t bestSpan = spanWith(j);
        for (int idx = 0; idx < 2; ++idx) {
            const uint32_t d = Save::isolatedDay(data.isolated[idx]);
            if (!d || d > high) continue;
            const uint32_t sp = spanWith(d);
            if (sp < bestSpan) {
                bestSpan = sp;
                bestIdx = idx;
            }
        }
        if (bestIdx >= 0) {
            const uint32_t absorbed = Save::isolatedDay(data.isolated[bestIdx]);
            data.isolated[bestIdx] = Save::dayId(j);
            minJ = std::min(minJ, absorbed);
            cutJ = std::max(cutJ, absorbed);
        } else {
            minJ = std::min(minJ, j);
            cutJ = std::max(cutJ, j);
        }
        pruneIsolatedCoveredBy(minJ, cutJ);
    }

    void mergeDateIntoBoundedTrack(uint32_t j, uint32_t &high, uint64_t &mask, uint32_t &minJ, uint32_t &cutJ) {
        if (j == 0u) return;
        if (high == 0u) {
            high = j;
            mask = 1ULL;
            minJ = j;
            cutJ = 0u;
            return;
        }
        if (j > high) {
            const uint32_t shift = std::min<uint32_t>(64u, j - high);
            for (uint32_t k = 64u; k > 64u - shift; --k)
                if ((mask >> (k - 1)) & 1ULL) expireOfflineDay(high - (k - 1), high, minJ, cutJ);
            advanceWindowWithCutoff(j, high, mask, cutJ, false);
        } else if (high - j < 64u) {
            mask |= 1ULL << (high - j);
            if (!cutJ) minJ = std::min(minJ, j);
        } else {
            expireOfflineDay(j, high, minJ, cutJ);
        }
    }

    void mergeIntervalIntoBoundedTrack(uint32_t lo, uint32_t hi, uint32_t &high, uint64_t &mask,
                                              uint32_t &minJ, uint32_t &cutJ) {
        if (lo == 0u || hi == 0u || lo > hi) return;
        // Merge small intervals or intervals already inside the 64-day window day-by-day so we never
        // seal an unrelated unplayed gap or mistake a cutJ==0 window minJ for a cutoff lower bound.
        if (hi - lo <= 3u || (high != 0u && lo <= high && (high - lo) < 64u && hi <= high)) {
            for (uint32_t d = lo; d <= hi; ++d)
                mergeDateIntoBoundedTrack(d, high, mask, minJ, cutJ);
            return;
        }
        mergeDateIntoBoundedTrack(hi, high, mask, minJ, cutJ);
        if (cutJ == 0u) {
            minJ = lo;
            cutJ = hi;
        } else {
            minJ = std::min(minJ, lo);
            if (hi > cutJ) cutJ = hi;
        }
        pruneIsolatedCoveredBy(minJ, cutJ);
    }

    static void foldDateIntoTrackT(uint32_t j, uint32_t anchor, uint64_t &mask, uint32_t &cutoff) {
        if (j == 0u || anchor == 0u || j > anchor) return;
        const uint32_t age = anchor - j;
        if (age < 64u) {
            mask |= (1ULL << age);
        } else if (j > cutoff) {
            cutoff = j;
        }
    }

    bool isDailyClaimed(uint32_t yyyymmdd) const {
        const uint32_t j = dateCodeToJdn(yyyymmdd);
        if (j == 0u) return true;
        if (yyyymmdd == data.day || data.hasIsolated(j)) return true;
        // Track T (Authoritative timeline): irrevocable cutoff + 64-day sliding window
        if (data.dailyCutoffJdn != 0u && j <= data.dailyCutoffJdn) return true;
        if (isBitSetInWindow(j, data.dailyAnchorJdn, data.dailyMask)) return true;
        // Track O (Active post-NTP offline continuation): 64-day window + bounded [min..cutoff] interval
        if (isBitSetInWindow(j, data.dailyOfflineJdn, data.dailyOfflineMask)) return true;
        if (data.dailyOfflineCutoffJdn != 0u && j >= data.dailyOfflineMinJdn && j <= data.dailyOfflineCutoffJdn)
            return true;
        // Track U (Pre-NTP offline / Quarantined future anomaly): 64-day window + bounded [min..cutoff] interval
        if (isBitSetInWindow(j, data.dailyHighJdn, data.dailyHighMask)) return true;
        if (data.dailyUntrustedCutoffJdn != 0u) {
            const uint32_t effMin =
                (isTrustedAuthority(timeSource) && isLegacyCutoffFuturePolluted(j))
                    ? data.dailyUntrustedCutoffJdn
                    : data.dailyUntrustedMinJdn;
            if (j >= effMin && j <= data.dailyUntrustedCutoffJdn) return true;
        }
        return false;
    }

    // Active reference anchor for non-authoritative clocks:
    // - Once Track T is established, Track O tracks normal offline progression cleanly independent of
    //   any quarantined future anomaly sitting in Track U!
    // - Before first authoritative sync, Track U serves as the pure-offline timeline.
    uint32_t activeOfflineRefAnchor() const {
        if (data.dailyAnchorJdn != 0u) {
            return (data.dailyOfflineJdn != 0u) ? std::max(data.dailyAnchorJdn, data.dailyOfflineJdn)
                                                : data.dailyAnchorJdn;
        }
        return data.dailyHighJdn;
    }

    bool hasFutureCluster() const {
        if (!data.dailyAnchorJdn || data.dailyHighJdn <= data.dailyAnchorJdn) return false;
        const bool futureCut = data.dailyUntrustedCutoffJdn > data.dailyAnchorJdn;
        const bool widened = data.dailyUntrustedCutoffJdn > data.dailyUntrustedMinJdn;
        unsigned isolatedCount = 0;
        for (auto id : data.isolated)
            if (Save::isolatedDay(id) > data.dailyAnchorJdn) ++isolatedCount;
        return (futureCut && (widened || isolatedCount)) || isolatedCount >= 2;
    }

    // True when a non-authoritative clock jumped >365d ahead of the active timeline (or attempted a large
    // unverified leap while Track U already holds a saturated multi-anomaly future quarantine) and daily bonus
    // is conservatively deferred until authoritative time sync confirms or corrects the calendar.
    bool dailyDeferredByFutureJump() const {
        const uint32_t j = dateCodeToJdn(today);
        if (j == 0u || timeSource == TimeSource::Invalid || isTrustedAuthority(timeSource)) return false;
        if (isDailyClaimed(today)) return false;
        const uint32_t refAnchor = activeOfflineRefAnchor();
        if (refAnchor != 0u && j > refAnchor && (j - refAnchor) > 365u) return true;
        if (hasFutureCluster() &&
            j >= data.dailyAnchorJdn && (data.dailyOfflineJdn == 0u || j >= data.dailyOfflineJdn)) {
            if (timeSource == TimeSource::ManualUser) return true;
            if (refAnchor != 0u && j > refAnchor && (j - refAnchor) > 30u) return true;
        }
        return false;
    }

    // B07 + B11 + B19 + B20 three-track daily eligibility:
    // - Track T (NetworkTrusted / HostSystem): strictly immune to untrusted/RTC/manual/phone glitches;
    //   never repeats across any span (0..1095+ days) via dailyMask + irrevocable dailyCutoffJdn.
    // - Track O (Post-NTP offline / RtcUncalibrated / PhoneAutoSync / ManualUser): supports multi-year
    //   continuous or gapped offline play (>63d gaps included!) even while Track U holds quarantined
    //   future RTC anomalies, while never advancing Track T's irrevocable cutoff.
    // - Track U (Pre-NTP offline / Quarantined future anomalies): protects all previously claimed future
    //   dates without blocking normal offline progression after NTP correction.
    bool dailyAvailable() const {
        const uint32_t j = dateCodeToJdn(today);
        if (j == 0u || timeSource == TimeSource::Invalid) return false;
        if (isDailyClaimed(today)) return false;

        if (isTrustedAuthority(timeSource)) {
            if (data.dailyAnchorJdn == 0u) return true;
            if (j >= data.dailyAnchorJdn) return true;
            return (data.dailyAnchorJdn - j) < 64u;
        }

        const uint32_t refAnchor = activeOfflineRefAnchor();
        if (refAnchor != 0u && j > refAnchor && (j - refAnchor) > 365u) return false;

        if (data.dailyAnchorJdn != 0u) {
            if (j < data.dailyAnchorJdn) return false;
            if (data.dailyOfflineJdn != 0u && j < data.dailyOfflineJdn) return false;
            // With multiple future anomalies (including isolated days),
            // allow normal forward RTC/phone offline cadence (<=30d per step) while deferring huge
            // single-step leaps / manual future jumps so erratic clocks cannot widen Track U across Track T.
            if (hasFutureCluster()) {
                if (timeSource == TimeSource::ManualUser) return false;
                if (refAnchor != 0u && j > refAnchor && (j - refAnchor) > 30u) return false;
            }
            return true;
        }
        if (data.dailyHighJdn != 0u && j < data.dailyHighJdn) return false;
        return true;
    }

    void reconcileTrustedDate(uint32_t j, bool claim) {
        // B15 + B19: One-time persisted rescue ONLY when explicitly migrated from offline PK02 v4
        // with a far-future cutoff; permanently clear the migration flag on first authoritative sync.
        if (isLegacyCutoffFuturePolluted(j)) {
            data.dailyUntrustedMinJdn = data.dailyUntrustedCutoffJdn;
        }
        data.dailyOriginFlags &= uint8_t(~DailyOriginLegacyV4Cutoff);

        advanceWindowWithCutoff(j, data.dailyAnchorJdn, data.dailyMask, data.dailyCutoffJdn, true, claim);
        for (auto &id : data.isolated) {
            const uint32_t day = Save::isolatedDay(id);
            if (day && day <= data.dailyAnchorJdn) {
                foldDateIntoTrackT(day, data.dailyAnchorJdn, data.dailyMask, data.dailyCutoffJdn);
                id = 0;
            }
        }
        data.dailyFlags |= 1u;

        // B20: Reconcile Track O against authoritative dailyAnchorJdn.
        // Dates <= dailyAnchorJdn fold into Track T; any future dates > dailyAnchorJdn are moved to
        // Quarantine Track U so Track O is immediately free for normal offline continuation!
        if (data.dailyOfflineJdn != 0u) {
            if (data.dailyOfflineCutoffJdn != 0u) {
                if (data.dailyOfflineCutoffJdn <= data.dailyAnchorJdn) {
                    if (data.dailyOfflineMinJdn == data.dailyOfflineCutoffJdn) {
                        foldDateIntoTrackT(data.dailyOfflineCutoffJdn, data.dailyAnchorJdn, data.dailyMask,
                                           data.dailyCutoffJdn);
                    } else if (data.dailyOfflineCutoffJdn > data.dailyCutoffJdn) {
                        data.dailyCutoffJdn = data.dailyOfflineCutoffJdn;
                    }
                } else {
                    if (data.dailyOfflineMinJdn <= data.dailyAnchorJdn) {
                        if (data.dailyOfflineMinJdn == data.dailyAnchorJdn) {
                            foldDateIntoTrackT(data.dailyAnchorJdn, data.dailyAnchorJdn, data.dailyMask,
                                               data.dailyCutoffJdn);
                        } else if (data.dailyAnchorJdn > data.dailyCutoffJdn) {
                            data.dailyCutoffJdn = data.dailyAnchorJdn;
                        }
                    }
                    const uint32_t futLo = std::max(data.dailyOfflineMinJdn, data.dailyAnchorJdn + 1u);
                    mergeIntervalIntoBoundedTrack(futLo, data.dailyOfflineCutoffJdn, data.dailyHighJdn,
                                                  data.dailyHighMask, data.dailyUntrustedMinJdn,
                                                  data.dailyUntrustedCutoffJdn);
                }
            }
            for (uint32_t k = 0; k < 64u; k++) {
                if (((data.dailyOfflineMask >> k) & 1ULL) == 0ULL) continue;
                const uint32_t oj = data.dailyOfflineJdn - k;
                if (oj <= data.dailyAnchorJdn) {
                    foldDateIntoTrackT(oj, data.dailyAnchorJdn, data.dailyMask, data.dailyCutoffJdn);
                } else {
                    mergeDateIntoBoundedTrack(oj, data.dailyHighJdn, data.dailyHighMask,
                                              data.dailyUntrustedMinJdn, data.dailyUntrustedCutoffJdn);
                }
            }
            data.dailyOfflineJdn = 0u;
            data.dailyOfflineMask = 0ULL;
            data.dailyOfflineMinJdn = 0u;
            data.dailyOfflineCutoffJdn = 0u;
        }

        // Reconcile Track U against authoritative dailyAnchorJdn.
        if (data.dailyHighJdn != 0u) {
            if (data.dailyAnchorJdn >= data.dailyHighJdn) {
                if (data.dailyUntrustedCutoffJdn != 0u) {
                    if (data.dailyUntrustedMinJdn == data.dailyUntrustedCutoffJdn) {
                        foldDateIntoTrackT(data.dailyUntrustedCutoffJdn, data.dailyAnchorJdn, data.dailyMask,
                                           data.dailyCutoffJdn);
                    } else if (data.dailyUntrustedCutoffJdn > data.dailyCutoffJdn) {
                        data.dailyCutoffJdn = data.dailyUntrustedCutoffJdn;
                    }
                }
                for (uint32_t k = 0; k < 64u; k++) {
                    if (((data.dailyHighMask >> k) & 1ULL) == 0ULL) continue;
                    foldDateIntoTrackT(data.dailyHighJdn - k, data.dailyAnchorJdn, data.dailyMask,
                                       data.dailyCutoffJdn);
                }
                data.dailyHighJdn = 0u;
                data.dailyHighMask = 0ULL;
                data.dailyUntrustedMinJdn = 0u;
                data.dailyUntrustedCutoffJdn = 0u;
            } else {
                // Track U still holds quarantined future dates > dailyAnchorJdn: fold any <= dailyAnchorJdn
                // portion into Track T while keeping all future dates protected in Track U.
                if (data.dailyUntrustedCutoffJdn != 0u && data.dailyUntrustedCutoffJdn <= data.dailyAnchorJdn) {
                    if (data.dailyUntrustedMinJdn == data.dailyUntrustedCutoffJdn) {
                        foldDateIntoTrackT(data.dailyUntrustedCutoffJdn, data.dailyAnchorJdn, data.dailyMask,
                                           data.dailyCutoffJdn);
                    } else if (data.dailyUntrustedCutoffJdn > data.dailyCutoffJdn) {
                        data.dailyCutoffJdn = data.dailyUntrustedCutoffJdn;
                    }
                    data.dailyUntrustedCutoffJdn = 0u;
                }
                for (uint32_t k = 0; k < 64u; k++) {
                    if (((data.dailyHighMask >> k) & 1ULL) == 0ULL) continue;
                    const uint32_t uj = data.dailyHighJdn - k;
                    if (uj <= data.dailyAnchorJdn) {
                        foldDateIntoTrackT(uj, data.dailyAnchorJdn, data.dailyMask, data.dailyCutoffJdn);
                        data.dailyHighMask &= ~(1ULL << k);
                    }
                }
                if (data.dailyUntrustedCutoffJdn == 0u) {
                    // Reclaim one future isolated day <= dailyHighJdn into Track U's idle point-cutoff slot
                    // so shared isolated[] slots stay available for Track O without sealing any unplayed gap.
                    int bestIdx = -1;
                    uint32_t bestDay = 0u;
                    for (int idx = 0; idx < 2; ++idx) {
                        const uint32_t d = Save::isolatedDay(data.isolated[idx]);
                        if (d > data.dailyAnchorJdn && d <= data.dailyHighJdn && (bestIdx < 0 || d < bestDay)) {
                            bestDay = d;
                            bestIdx = idx;
                        }
                    }
                    if (bestIdx >= 0) {
                        data.dailyUntrustedMinJdn = bestDay;
                        data.dailyUntrustedCutoffJdn = bestDay;
                        data.isolated[bestIdx] = 0u;
                    } else {
                        const uint32_t ear = Save::earliestSetBitJdn(data.dailyHighJdn, data.dailyHighMask);
                        if (ear != 0u) data.dailyUntrustedMinJdn = ear;
                    }
                }
            }
        }
    }

    void recordDailyClaim(uint32_t yyyymmdd) {
        const uint32_t j = dateCodeToJdn(yyyymmdd);
        if (j == 0u) return;
        data.day = yyyymmdd;
        if (isTrustedAuthority(timeSource)) {
            reconcileTrustedDate(j, true);
        } else if (data.dailyAnchorJdn != 0u) {
            // Post-NTP non-authoritative claim writes ONLY to Track O — NEVER touches Track T or Track U!
            mergeDateIntoBoundedTrack(j, data.dailyOfflineJdn, data.dailyOfflineMask, data.dailyOfflineMinJdn,
                                      data.dailyOfflineCutoffJdn);
        } else {
            // Pre-NTP non-authoritative claim writes ONLY to Track U — NEVER touches Track T!
            mergeDateIntoBoundedTrack(j, data.dailyHighJdn, data.dailyHighMask, data.dailyUntrustedMinJdn,
                                      data.dailyUntrustedCutoffJdn);
        }
    }

    void showNotice(NoticeKind k, float sec) {
        noticeKind = k;
        notice = sec;
    }
    void clearNotice() {
        noticeKind = NoticeNone;
        notice = 0;
    }
    void playSound(SoundEvent ev) {
        if (ev == SoundEvent::None) return;
        auto prio = [](SoundEvent e) -> int {
            switch (e) {
            case SoundEvent::ChimeConcert:
            case SoundEvent::Discovery:
            case SoundEvent::CrabShy: return 4;
            case SoundEvent::LuckyPearl:
            case SoundEvent::ChimeBell:
            case SoundEvent::PufferPuff:
            case SoundEvent::HuffPout: return 3;
            case SoundEvent::BubblePop:
            case SoundEvent::KeepyBoop:
            case SoundEvent::ClamOpen:
            case SoundEvent::SurfaceKiss:
            case SoundEvent::VortexSwirl:
            case SoundEvent::FeedEat:
            case SoundEvent::TapWater: return 2;
            default: return 1;
            }
        };
        if (pendingSound == SoundEvent::None || prio(ev) >= prio(pendingSound)) {
            pendingSound = ev;
        }
    }
    SoundEvent consumeSound() {
        const SoundEvent ev = pendingSound;
        pendingSound = SoundEvent::None;
        return ev;
    }
    int random(int n) {
        data.seed = data.seed * 1664525u + 1013904223u;
        return (data.seed >> 8) % n;
    }
    void mark(bool settingOnly = false) {
        if (saveReadOnly) return;
        if (!dirty)
            settingOnlyDirty = settingOnly;
        else if (!settingOnly)
            settingOnlyDirty = false;
        dirty = true;
        checkpoint = 0;
    }

    // Strict A/B slot loader with explicit SlotReadStatus & ParkLoadStatus classification.
    template <class ReadSlot>
    ParkLoadStatus loadSlots(ReadSlot readSlot, uint8_t *buf0, uint8_t *buf1, size_t cap) {
        saveReadOnly = false;
        loadRetryNeeded = false;
        migrationPending = false;
        roundRecoveredDropped = false;
        detectedFutureVersion = 0u;
        detectedOversizedBytes = 0u;
        lastValidSlot = -1;
        lastSaveError = ParkSaveError::None;

        enum SlotKind : uint8_t { SK_NotFound, SK_Valid, SK_Corrupted, SK_ReadError, SK_Future, SK_Oversized };
        uint8_t *bufs[2] = {buf0, buf1};
        size_t lens[2] = {0u, 0u};
        SlotKind kinds[2] = {SK_NotFound, SK_NotFound};
        DecodeMeta metas[2]{};

        for (int s = 0; s < 2; s++) {
            const SlotReadStatus rs = readSlot(s, bufs[s], cap, lens[s]);
            if (rs == SlotReadStatus::NotFound) {
                kinds[s] = SK_NotFound;
            } else if (rs == SlotReadStatus::Oversized) {
                kinds[s] = SK_Oversized;
                if (lens[s] > detectedOversizedBytes) detectedOversizedBytes = lens[s];
            } else if (rs == SlotReadStatus::ReadError) {
                kinds[s] = SK_ReadError;
            } else if (rs == SlotReadStatus::Corrupted) {
                kinds[s] = SK_Corrupted;
            } else {
                if (lens[s] == 0u || lens[s] > cap) {
                    kinds[s] = lens[s] > cap ? SK_Oversized : SK_Corrupted;
                    if (lens[s] > cap && lens[s] > detectedOversizedBytes) detectedOversizedBytes = lens[s];
                } else if (decodeSave(bufs[s], lens[s], nullptr, &metas[s])) {
                    kinds[s] = SK_Valid;
                } else if (metas[s].isFutureVersion) {
                    kinds[s] = SK_Future;
                    if (metas[s].formatVersion > detectedFutureVersion)
                        detectedFutureVersion = metas[s].formatVersion;
                } else {
                    kinds[s] = SK_Corrupted;
                }
            }
        }

        const bool v0 = kinds[0] == SK_Valid;
        const bool v1 = kinds[1] == SK_Valid;
        const bool anyFuture = kinds[0] == SK_Future || kinds[1] == SK_Future;
        const bool anyOversized = kinds[0] == SK_Oversized || kinds[1] == SK_Oversized;
        const bool anyReadErr = kinds[0] == SK_ReadError || kinds[1] == SK_ReadError;
        const bool anyCorrupt = kinds[0] == SK_Corrupted || kinds[1] == SK_Corrupted;

        int winner = -1;
        if (v0 && v1) {
            winner = (int32_t(metas[0].seq - metas[1].seq) > 0) ? 0 : 1;
        } else if (v0) {
            winner = 0;
        } else if (v1) {
            winner = 1;
        }
        if (winner >= 0) {
            DecodeMeta winMeta{};
            if (decodeSave(bufs[winner], lens[winner], &data, &winMeta)) {
                lastValidSlot = int8_t(winner);
                roundRecoveredDropped = winMeta.roundDropped;
                migrationPending =
                    winMeta.migratedFromLegacyV1 || winMeta.migratedFromOlderV2Family || winMeta.roundDropped;
            } else {
                winner = -1;
            }
        }

        if (anyOversized) {
            loadStatus = ParkLoadStatus::Oversized;
            saveReadOnly = true;
            migrationPending = false;
            return loadStatus;
        }
        if (anyFuture) {
            loadStatus = ParkLoadStatus::UnsupportedVersion;
            saveReadOnly = true;
            migrationPending = false;
            return loadStatus;
        }
        if (anyReadErr) {
            loadStatus = ParkLoadStatus::ReadError;
            saveReadOnly = true;
            loadRetryNeeded = true;
            migrationPending = false;
            return loadStatus;
        }
        if (winner >= 0) {
            loadStatus = (anyCorrupt || roundRecoveredDropped || migrationPending)
                             ? ParkLoadStatus::Recovered
                             : ParkLoadStatus::Loaded;
            if (migrationPending) dirty = true;
            return loadStatus;
        }
        if (anyCorrupt) {
            loadStatus = ParkLoadStatus::Corrupted;
            saveReadOnly = true;
            return loadStatus;
        }
        loadStatus = ParkLoadStatus::Empty;
        return loadStatus;
    }

    template <class WriteBytes> bool saveEncoded(WriteBytes writeSlot, uint8_t *buf, size_t cap) {
        if (saveReadOnly) {
            dirty = false;
            settingOnlyDirty = false;
            lastSaveError = ParkSaveError::ReadOnly;
            return false;
        }
        if (!dirty) {
            lastSaveError = ParkSaveError::None;
            return true;
        }
        if (!buf || cap < IdleEncodedSaveBytes) {
            lastSaveError = ParkSaveError::BufferTooSmall;
            saveError = true;
            return false;
        }
        if (!data.fieldsValid()) {
            lastSaveError = ParkSaveError::EncodeInvalid;
            saveError = true;
            return false;
        }
        const uint32_t prevSeq = data.seq;
        const int targetSlot = (lastValidSlot >= 0) ? (1 - int(lastValidSlot)) : int((prevSeq + 1u) & 1u);
        ++data.seq;
        const size_t n = encodeSave(data, buf, cap);
        if (n == 0u) {
            data.seq = prevSeq;
            lastSaveError = (cap < MaxEncodedSaveBytes) ? ParkSaveError::BufferTooSmall
                                                        : ParkSaveError::EncodeInvalid;
            saveError = true;
            return false;
        }
        if (!writeSlot(targetSlot, buf, n)) {
            data.seq = prevSeq;
            lastSaveError = ParkSaveError::WriteFailed;
            saveError = true;
            return false;
        }
        lastValidSlot = int8_t(targetSlot);
        dirty = false;
        settingOnlyDirty = false;
        saveError = false;
        lastSaveError = ParkSaveError::None;
        migrationPending = false;
        return true;
    }

    void sync(Scene &s) {
        if (dirty || saveReadOnly) return;
        for (unsigned i = 0; i < HiddenSpeciesCount; i++)
            if ((data.fish & (1u << i)) && !(s.unlockedHidden & (1u << i))) s.unlockHidden(i);
        if ((data.owned & 1) && !s.isCharmUnlocked(1)) s.unlockCharm(1);
        if ((data.owned & 16) && !s.isCharmUnlocked(3)) s.unlockCharm(3);
        if (equipAfterSave && !s.isCharmEquipped(equipAfterSave)) s.toggleCharm(equipAfterSave);
        equipAfterSave = 0;
    }
    void enter() {
        page = Lobby;
        requireReleaseIfHeld();
        tilt.reset();
        if (roundRecoveredDropped && !saveReadOnly) {
            roundRecoveredDropped = false;
            showNotice(NoticePartialRecovery, 2.5f);
        } else {
            clearNotice();
        }
    }
    void pause() {
        if (playing()) {
            page = Pause;
            if (!saveReadOnly) mark();
        }
        requireReleaseIfHeld();
        tilt.reset();
    }
    void resume() {
        if (saveReadOnly || !data.hasRound || !data.roundValid()) return;
        page = Play;
        requireReleaseIfHeld();
        tilt.resetCalibration();
        imuFailHint = 0.f;
        clearNotice();
    }
    void onHardwareImuReinit() {
        // After hardware IMU re-init + stability validation: clear any stale steering output without
        // wiping an already-valid calibration zero on the same axis mapping.
        tilt.clearOutput();
        tilt.failElapsed = 0.f;
    }
    void onAxisMappingChanged() {
        tilt.resetCalibration();
        imuFailHint = 0.f;
    }
    void sensor(float x, float y, float z, float rate, float dt, bool ok, uint32_t outageMs = 0) {
        if (!motionGame()) return;
        const bool wasImu = imu;
        const bool wasUnavailable = tilt.unavailable;
        if (ok) {
            if (tilt.update(x, y, z, rate, dt, data.sensitivity, held)) {
                imu = true;
                imuFailHint = 0.f;
                return;
            }
            // Still calibrating or corrupt/out-of-range sample already degraded inside tilt.update.
        } else {
            tilt.invalidateSample(dt, outageMs);
        }
        if (tilt.unavailable || !tilt.ready) {
            imu = false;
            if (tilt.unavailable && (wasImu || !wasUnavailable)) imuFailHint = 3.5f;
        }
    }
    void respawn(Actor &a, int i, bool initial = false) {
        auto &r = data.r;
        int l = r.level;
        a.phase = random(628) * .01f;
        a.kind = random(3);
        a.x = 22 + random(276);
        a.y = 64 + random(150);
        if (r.game == Coins) {
            a.kind = random(l == 0 ? 6 : l < 2 ? 9 : 10);
            a.v = 52 + 8 * l + random(25);
            a.y = initial ? (44 - i * 43) : (40 - random(52));
        } else if (r.game == Grow || r.game == Guard) {
            a.v = (36 + random(24) + l * 9) * (random(2) ? 1 : -1);
            a.x = a.v > 0 ? -19 : 339;
            // B08: Stagger initial spawns FURTHER off-screen behind their entry edge
            // (a.v > 0 enters from left <= -19; a.v < 0 enters from right >= 339),
            // guaranteeing >= 179 px clearance from player spawn (160, 126) on Frame 1.
            if (initial) a.x -= copysignf(i * 38.f, a.v);
            if (r.game == Guard)
                a.kind = i == 0 ? 3 : (i == 1 && l >= 2 ? 4 : random(3));
            else if (!i)
                a.kind = 0;
        }
    }
    void start(int game, int l) {
        // B06: Enforce the exact same unlock rules across UI, recovery, and direct start().
        if (saveReadOnly || game < 0 || game >= Games || l < 0 || l >= Stages) return;
        if (game >= data.open() || l >= data.available(game)) return;
        data.r = Round{};
        auto &r = data.r;
        r.game = Game(game);
        r.level = l;
        selected = game;
        data.hasRound = 1;
        if (game == Maze) {
            r.x = 25;
            r.y = 128;
        }
        if (game == Coins) r.y = 207;
        if (game == Feed) {
            r.x = 66;
            r.y = Round::FeedStartY;
            r.food = 0;
            r.hold = Round::FeedHoldSec;
        }
        if (game == Claw) {
            r.x = 26;
            r.y = Round::ClawTopY;
            r.vx = r.clawSpeed();
        }
        for (int i = 0; i < r.count(); i++) {
            auto &a = r.a[i];
            respawn(a, i, true);
            if (game == Claw) {
                a.x = Round::ClawSlotOriginX + Round::ClawSlotStepX * float(i);
                a.y = 179 + (i % 2) * 16;
                a.kind = (i + l) % 6;
                if (i == 4) a.kind = 6 + random(4);
                if (i == 5 && random(4) == 0) a.kind = 10 + random(2);
            }
            if (game == Feed) {
                a.x = (i + .5f) * 320 / r.count();
                a.y = 200;
                a.kind = i;
            }
        }
        if (game == Pairs) {
            int n = r.target() * 2;
            for (int i = 0; i < n; i++)
                r.cards[i] = i / 2;
            for (int i = n - 1; i > 0; i--)
                std::swap(r.cards[i], r.cards[random(i + 1)]);
        }
        reward = 0;
        rewardFirst = rewardReplay = rewardStreak = rewardDaily = rewardAch = 0;
        resultNewBest = false;
        clawLastNew = false;
        clawLastMissed = false;
        lastClawToy = -1;
        lastClawToyNew = false;
        feedBarrierHit = false;
        mazePortalShield = false;
        mazeIntroDone = false;
        damageFlash = 0.f;
        clawOpenAnim = 1.f;
        clearPopFx();
        newFish = -1;
        unlockBanner = BannerNone;
        goalDaily = false;
        resume();
        mark();
    }
    void finish(bool success) {
        if (saveReadOnly || !playing() || !data.hasRound) return;
        auto &r = data.r;
        int g = r.game, l = r.level;
        page = Result;
        won = success;
        data.hasRound = 0;
        requireReleaseIfHeld();
        tilt.reset();
        clearNotice();
        mark();
        reward = 0;
        rewardFirst = rewardReplay = rewardStreak = rewardDaily = rewardAch = 0;
        resultNewBest = false;
        int &best = data.best[g][l];
        int score = g == Maze    ? std::max(1, int(r.t * 10))
                    : g == Pairs ? r.moves
                    : g == Guard ? int(r.t * 10)
                                 : r.score;
        if (g == Maze || g == Pairs) {
            if (success && (!best || score < best)) {
                resultNewBest = true;
                best = score;
            }
        } else if (success && score > best) {
            resultNewBest = true;
            best = score;
        }
        if (!success) {
            data.streak = 0;
            playSound(SoundEvent::CrabShy);
            return;
        }
        if (data.wins[g] < 65535) data.wins[g]++;
        if (g == Pairs) ++data.pairWins;
        bool first = !(data.completed[g] & (1 << l));
        data.completed[g] |= 1 << l;
        if (first)
            rewardFirst = 6;
        else
            rewardReplay = 1;
        reward = first ? 6 : 1;
        if (++data.streak >= 3) {
            data.streak = 0;
            rewardStreak = 3;
            reward += 3;
        }
        if (dailyAvailable() && daily() == g) {
            recordDailyClaim(today);
            goalDaily = true;
            rewardDaily = 5;
            reward += 5;
        }
        auto badge = [&](int bit, bool ok) {
            if (ok && !(data.ach & bit)) {
                data.ach |= bit;
                rewardAch = uint8_t(rewardAch + 4);
                reward += 4;
            }
        };
        badge(1, data.combo >= 5);
        badge(2, data.coins >= 50);
        badge(4, bits(data.toys) >= 6);
        badge(8, data.cleared() >= 24);
        if (first && g == Feed && l == 1) unlockBanner = BannerPinkFood;
        if (first && g == Feed && l == 3) unlockBanner = BannerGreenFood;
        if (first && g == Guard && l == 1) {
            data.owned |= 4;
            if (data.skin == 0) data.skin = 1;
            unlockBanner = BannerGoldPuffer;
        }
        if (first && g == Guard && l == 5) {
            data.skin = 2;
            unlockBanner = BannerSpottedPuffer;
        }
        if ((g == Claw && bits(data.toys) >= 6) || (g != Claw && l == 2)) {
            const int slots[] = {1, 3, 2, 0, 0, 2, 3, 1};
            int slot = slots[g];
            if (!(data.fish & (1 << slot))) newFish = slot;
            data.fish |= 1 << slot;
        }
        const uint32_t nextEarned = data.earned + uint32_t(reward);
        data.earned = nextEarned > MaxSafePearls ? MaxSafePearls : nextEarned;
        playSound(goalDaily || newFish >= 0 ? SoundEvent::ChimeConcert : SoundEvent::Discovery);
    }
    void collect(int id) {
        if (saveReadOnly || id < 0 || id >= 12) return;
        data.toys |= 1u << id;
        for (int i = 5; i > 0; i--)
            data.recent[i] = data.recent[i - 1];
        data.recent[0] = id + 1;
        if (bits(data.toys) >= 6) {
            data.owned |= 16;
            if (!(data.fish & 4)) newFish = 2;
            data.fish |= 4;
        }
        mark();
    }
    void tapCard(int x, int y) {
        if (saveReadOnly) return;
        auto &r = data.r;
        if (y < 42 || y >= 234) return;
        int i = (y - 42) * r.rows() / 192 * r.columns() + x * r.columns() / 320;
        if (i < 0 || i >= 2 * r.target() || (r.matched & (1 << i))) return;
        if (r.second >= 0) {
            // Allow snappy next-card flip after viewing a mismatch >= 0.22s without bypassing moveCap or match pop.
            if (r.cards[r.first] == r.cards[r.second] || r.fx > .30f) return;
            r.first = r.second = -1;
            r.fx = 0.f;
            if (r.moves >= r.moveCap()) {
                // Immediately settle final-move loss so data.r NEVER sits in an invalid (moves==moveCap && second<0) state!
                playSound(SoundEvent::SandDrop);
                finish(false);
                return;
            }
        }
        if (i == r.first) return;
        if (r.first < 0) {
            r.first = i;
            playSound(SoundEvent::TurntableTick);
        } else {
            r.second = i;
            r.fx = (r.cards[r.first] == r.cards[r.second]) ? .36f : .52f;
            r.moves++;
            playSound(SoundEvent::TurntableTick);
        }
    }
    void hit() {
        auto &r = data.r;
        if (r.shield > 0 || r.hp <= 0) return;
        --r.hp;
        r.shield = 1.4f;
        r.fx = .55f;
        r.last = -1;
        mazePortalShield = false;
        damageFlash = .42f;
        spawnPopFx(PopFxKind::Ring, r.x, r.y, 0xFC71u, .45f);
        playSound(r.game == Guard ? SoundEvent::PufferPuff : SoundEvent::HuffPout);
        if (r.game == Guard && r.hp > 0)
            for (int i = 0; i < r.count(); ++i) {
                auto &a = r.a[i];
                if (a.kind < 3 && near(a.x, a.y, r.x, r.y, 69)) a.x += a.x < r.x ? -80 : 80;
            }
    }
    void feed(float dt) {
        auto &r = data.r;
        if (r.hp <= 0) return;
        for (int i = 0; i < r.count(); i++) {
            Actor &a = r.a[i];
            a.x = r.feedFishX(i, r.t);
        }
        if (r.fx > 0) return;
        if (r.vy == 0) {
            if (r.hold > 0)
                r.hold = std::max(0.f, r.hold - dt);
            else
                r.vy = Round::FeedDropSpeed;
        }
        r.y += r.vy * dt * (r.level >= 3 && r.y >= 142 ? .64f : 1.f);
        const bool hitBarrier = (r.level >= 3 && fabsf(r.y - 132) < 9 && fabsf(r.x - r.barrierX()) < 23);
        bool missed = r.y > Round::FeedMissY || hitBarrier;
        bool wrongFlavor = false;
        int matchedIdx = -1;
        if (!missed) {
            for (int i = 0; i < r.count(); i++) {
                if (near(r.x, r.y, r.a[i].x, 187, 24)) {
                    const bool ok = (r.food == i) || universalFoodActive();
                    if (!ok)
                        wrongFlavor = true;
                    else if (matchedIdx < 0)
                        matchedIdx = i;
                }
            }
        }
        if (missed || wrongFlavor) {
            feedBarrierHit = hitBarrier && !wrongFlavor;
            r.last = wrongFlavor ? -2 : -3;
            r.combo = 0;
            r.hp = std::max(0, r.hp - 1);
            r.fx = .48f;
            damageFlash = .36f;
            spawnPopFx(PopFxKind::Ring, r.x, r.y, 0xFC71u, .42f);
            playSound(SoundEvent::HuffPout);
        } else if (matchedIdx >= 0) {
            feedBarrierHit = false;
            r.last = matchedIdx;
            r.score++;
            r.combo++;
            data.combo = std::max(data.combo, r.combo);
            r.fx = .52f;
            spawnPopFx(PopFxKind::Plus1, r.a[matchedIdx].x, 162.f, 0xFE8Du, .68f);
            if (r.combo >= 3) spawnPopFx(PopFxKind::Ring, r.a[matchedIdx].x, 188.f, 0xFE8Du, .55f);
            playSound(r.combo >= 3 ? SoundEvent::LuckyPearl : SoundEvent::FeedEat);
        }
        if (r.fx > 0) {
            r.y = Round::FeedSpawnY;
            r.vy = 0;
            r.hold = Round::FeedHoldSec;
            r.food = random(r.count());
        }
    }
    void maze(float dx, float dy) {
        auto &r = data.r;
        if (r.hp <= 0) return;
        if (r.t < .9f) {
            r.vx = r.vy = 0;
            return;
        }
        if (!mazeIntroDone) {
            mazeIntroDone = true;
            if (r.t < 1.15f) playSound(SoundEvent::TapWater);
        }
        float mx = limit(r.x + dx, Round::MazeMinX, Round::MazeMaxX),
              my = limit(r.y + dy, Round::MazeMinY, Round::MazeMaxY);
        if (!r.mazeBlocked(mx, r.y))
            r.x = mx;
        else
            r.vx = 0;
        if (!r.mazeBlocked(r.x, my))
            r.y = my;
        else
            r.vy = 0;
        if (r.level >= 2 && near(r.x, r.y, r.starX(), r.starY(), 16)) hit();
        if (r.hp <= 0) return;
        if (r.level >= 3 && near(r.x, r.y, r.kelpX(), r.kelpY(), 16)) hit();
        if (r.hp <= 0) return;
        if (r.level >= 4 && near(r.x, r.y, 94, 142, 16)) {
            r.x = 224;
            r.y = 62;
            r.vx = r.vy = 0;
            r.shield = std::max(r.shield, .7f);
            r.fx = .35f;
            mazePortalShield = true;
            spawnPopFx(PopFxKind::Ring, 94.f, 142.f, 0xD41Fu, .45f);
            spawnPopFx(PopFxKind::Ring, 224.f, 62.f, 0x7E7Fu, .55f);
            playSound(SoundEvent::VortexSwirl);
        }
        if (r.level == 5 && r.x > 258 && r.hold < 1) r.x = 258;
        if (r.level == 5 && r.hold < 1 && near(r.x, r.y, 221, 199, 17)) {
            r.hold = 1;
            spawnPopFx(PopFxKind::DoorOpen, 265.f, 128.f, 0xFE8Du, .90f);
            playSound(SoundEvent::ChimeBell);
        }
        if (r.atMazeGoal()) r.score = 1;
    }
    void swim(float dt) {
        auto &r = data.r;
        if (r.hp <= 0) return;
        const int n = r.count();
        const int startScore = r.score;

        // B01: Immutable collision snapshot so respawning never reclassifies a hazard as a reward!
        struct CollisionSnap {
            uint8_t index;
            int8_t origKind;
            bool hazard;
        };
        CollisionSnap hits[10]{};
        int hitCnt = 0;

        auto classifyHazard = [&](int kind) -> bool {
            if (r.game == Coins) return kind == 0;
            if (r.game == Grow) return !(kind == 0 || (kind == 1 && startScore >= 2));
            return kind < 3; // Guard
        };

        // Phase 1: Advance positions and snapshot all collisions using original actor kinds.
        for (int i = 0; i < n; i++) {
            auto &a = r.a[i];
            if (r.game == Coins) {
                a.y += a.v * dt;
                if (near(r.x, r.y, a.x, a.y, 22)) {
                    hits[hitCnt++] = {uint8_t(i), int8_t(a.kind), classifyHazard(a.kind)};
                } else if (a.y > 244) {
                    respawn(a, i);
                }
            } else {
                a.x += a.v * dt * (r.slow > 0 ? .45f : 1);
                if (r.level && a.kind != 0)
                    a.y = limit(a.y + dt * 28 * cosf(r.t * (1 + a.kind % 2) + a.phase), 58, 218);
                if (a.x > 350 || a.x < -30) {
                    if (a.x * a.v > 0) respawn(a, i);
                    continue;
                }
                if (a.x < 0.f || a.x > 320.f) continue;
                if (near(a.x, a.y, r.x, r.y, 21 + startScore * (r.game == Grow ? .55f : 0))) {
                    hits[hitCnt++] = {uint8_t(i), int8_t(a.kind), classifyHazard(a.kind)};
                }
            }
        }

        // Phase 2: Resolve ALL original hazards first (fatal damage immediately stops rewards & buffs).
        for (int h = 0; h < hitCnt; h++) {
            if (!hits[h].hazard) continue;
            if (r.shield > 0.f) {
                const auto &ha = r.a[hits[h].index];
                spawnPopFx(PopFxKind::Ring, ha.x, ha.y, 0x8F7Au, .42f);
                playSound(SoundEvent::KeepyBoop);
                continue;
            }
            hit();
            if (r.hp <= 0) return;
        }

        // Phase 3: Still alive -> resolve ONLY original non-hazard rewards & buffs using snapshotted kind.
        for (int h = 0; h < hitCnt; h++) {
            if (hits[h].hazard) continue;
            const int k = hits[h].origKind;
            if (r.game == Coins) {
                r.score += k == 9 ? 5 : k >= 6 ? 2 : 1;
                if (k < 6) ++data.coins;
                if (k == 9) {
                    r.last = 5;
                    r.fx = .48f;
                    spawnPopFx(PopFxKind::Plus5, r.x, r.y - 16.f, 0xFE8Du, .80f);
                } else {
                    spawnPopFx(k >= 6 ? PopFxKind::Plus2 : PopFxKind::Plus1,
                               r.x, r.y - 12.f, k >= 6 ? 0xFFFBu : 0xFE8Du, .62f);
                }
                playSound(k == 9 ? SoundEvent::LuckyPearl : (k >= 6 ? SoundEvent::BubblePop : SoundEvent::TapWater));
            } else if (r.game == Grow) {
                const int prevScore = r.score;
                r.score++;
                r.fx = .2f;
                if (prevScore < 2 && r.score >= 2)
                    spawnPopFx(PopFxKind::GrowUp, r.x, r.y - 14.f, 0xFE8Du, 1.05f);
                else
                    spawnPopFx(PopFxKind::Ring, r.x, r.y, 0x8F7Au, .40f);
                playSound(SoundEvent::FeedEat);
            } else {
                if (k == 3) {
                    r.shield = 3;
                    spawnPopFx(PopFxKind::Ring, r.x, r.y, 0x8F7Au, .50f);
                    playSound(SoundEvent::ChimeBell);
                } else if (k == 4) {
                    r.slow = 4;
                    spawnPopFx(PopFxKind::Ring, r.x, r.y, 0x7E7Fu, .50f);
                    playSound(SoundEvent::SurfaceKiss);
                }
            }
        }

        // Phase 4: Unified single respawn for each collided actor (new spawns never collide this step).
        for (int h = 0; h < hitCnt; h++) {
            const int i = hits[h].index;
            respawn(r.a[i], i);
        }

        if (r.game == Guard && r.hp > 0) r.score = int(r.t);
    }
    void crane(float dt) {
        auto &r = data.r;
        if (!r.claw) {
            r.x += dt * r.vx;
            if (r.x < Round::ClawMinX || r.x > Round::ClawMaxX) r.vx = -r.vx;
            r.x = limit(r.x, Round::ClawMinX, Round::ClawMaxX);
        } else if (r.claw == 1) {
            r.y += dt * Round::ClawDownSpeed;
            if (r.y >= Round::ClawBottomY) {
                int i = r.clawNearestItem();
                if (fabsf(r.a[i].x - r.x) <= Round::ClawGrabRadius || r.miss >= 1) {
                    r.item = i;
                    r.miss = 0;
                    clawLastMissed = false;
                    playSound(SoundEvent::ClamOpen);
                } else {
                    ++r.miss;
                    clawLastMissed = true;
                    clawLastNew = false;
                    spawnPopFx(PopFxKind::Missed, r.x, r.y + 4.f, 0xFC71u, .85f);
                    playSound(SoundEvent::SandDrop);
                }
                r.claw = 2;
            }
        } else if ((r.y -= dt * Round::ClawUpSpeed) <= Round::ClawTopY) {
            r.y = Round::ClawTopY;
            r.claw = 0;
            if (r.item >= 0) {
                int id = r.a[r.item].kind;
                const bool wasNew = (id >= 0 && id < 12) ? ((data.toys & (1u << id)) == 0u) : false;
                collect(id);
                r.last = id;
                r.score++;
                r.fx = .8f;
                clawLastNew = wasNew;
                clawLastMissed = false;
                lastClawToy = int8_t(id);
                lastClawToyNew = wasNew;
                spawnPopFx(wasNew ? PopFxKind::NewToy : PopFxKind::Plus1,
                           r.x, r.y + 18.f, wasNew ? 0xFE8Du : 0x8F7Au, .95f);
                playSound(id >= 6 ? SoundEvent::LuckyPearl : SoundEvent::BubblePop);
                auto rollToy = [&]() {
                    const int roll = random(10);
                    return roll < 6 ? random(6) : roll < 9 ? 6 + random(4) : 10 + random(2);
                };
                int nextToy = rollToy();
                if ((data.toys & (1u << nextToy)) != 0u) nextToy = rollToy();
                r.a[r.item].kind = nextToy;
                r.item = -1;
            }
        }
    }
    void step(float dt) {
        if (saveReadOnly || !playing()) return;
        auto &r = data.r;
        if (r.hp <= 0) {
            finish(false);
            return;
        }
        // B04: Pairs is move-limited, not time-limited; saturate r.t below validation ceiling.
        if (r.game == Pairs)
            r.t = std::min(MaxRoundTimerSec, r.t + dt);
        else
            r.t += dt;
        r.fx = std::max(0.f, r.fx - dt);
        r.shield = std::max(0.f, r.shield - dt);
        if (r.shield <= 0.f) mazePortalShield = false;
        r.slow = std::max(0.f, r.slow - dt);
        float x = tilt.fx, y = tilt.fy;
        if (steer && held && !waitForRelease && !(r.game == Feed && feedTapCandidate)) {
            const int steerY = std::max(40, ty);
            x = limit((tx - r.x) / 30, -1, 1);
            y = limit((steerY - r.y) / 30, -1, 1);
        }
        float speed = r.game == Maze ? 99 : 155, k = dt * (r.game == Maze ? 7 : 14);
        if (r.game == Maze && r.t < .9f) {
            r.vx = r.vy = 0;
        } else {
            if (r.game != Claw) r.vx += (x * speed - r.vx) * k;
            if (r.game != Feed) r.vy += (y * speed - r.vy) * k;
        }
        if (r.game == Feed || r.game == Coins || r.game == Grow || r.game == Guard || r.game == Balance)
            r.x = limit(r.x + r.vx * dt, 15, 305);
        if (r.game == Grow || r.game == Guard || r.game == Balance) r.y = limit(r.y + r.vy * dt, 56, 222);
        switch (r.game) {
        case Feed:
            feed(dt);
            break;
        case Maze:
            maze(r.vx * dt, r.vy * dt);
            break;
        case Coins:
        case Grow:
        case Guard:
            swim(dt);
            break;
        case Claw:
            crane(dt);
            break;
        case Pairs:
            if (r.second >= 0 && r.fx <= 0) {
                if (r.cards[r.first] == r.cards[r.second]) {
                    const int c2 = r.second;
                    const int cw = 320 / r.columns(), ch = 192 / r.rows();
                    const float cx = float((c2 % r.columns()) * cw + cw / 2);
                    const float cy = float(42 + (c2 / r.columns()) * ch + ch / 2);
                    r.matched |= (1 << r.first) | (1 << r.second);
                    r.score++;
                    spawnPopFx(PopFxKind::Ring, cx, cy, 0x8F7Au, .42f);
                    spawnPopFx(PopFxKind::Plus1, cx, cy - 10.f, 0xFE8Du, .62f);
                    playSound(SoundEvent::BubblePop);
                } else {
                    playSound(SoundEvent::SandDrop);
                }
                r.first = r.second = -1;
            }
            break;
        case Balance: {
            r.x = limit(r.x + dt * (24 + 6 * r.level) * cosf(r.t * 1.6f), 15, 305);
            r.y = limit(r.y + dt * 24 * sinf(r.t), 54, 222);
            if (near(r.x, r.y, r.nestX(), r.nestY(), 37 - r.level * 2)) r.hold += dt;
            const int prevScore = r.score;
            r.score = int(r.hold);
            if (r.score > prevScore) {
                spawnPopFx(PopFxKind::Plus1, r.x, r.y - 14.f, 0xFE8Du, .62f);
                spawnPopFx(PopFxKind::Ring, r.nestX(), r.nestY(), 0x8F7Au, .45f);
                playSound(SoundEvent::MusicNote2);
            }
            break;
        }
        default:
            break;
        }
        if (r.hp <= 0)
            finish(false);
        else if (r.score >= r.target())
            finish(true);
        else if (r.game == Pairs ? (r.moves >= r.moveCap() && r.second < 0) : r.t >= r.seconds())
            finish(false);
    }
    void tick(float dt) {
        if (!active() || dt <= 0 || !std::isfinite(dt)) return;
        dt = std::min(.1f, dt);
        clock = fmodf(clock + dt, 600.f);
        if (notice > 0) {
            notice = std::max(0.f, notice - dt);
            if (notice <= 0) noticeKind = NoticeNone;
        }
        if (imuFailHint > 0.f) imuFailHint = std::max(0.f, imuFailHint - dt);
        if (damageFlash > 0.f) damageFlash = std::max(0.f, damageFlash - dt);
        for (auto &fx : popFx) {
            if (fx.kind == PopFxKind::None) continue;
            fx.age += dt;
            if (fx.age >= fx.dur) fx.kind = PopFxKind::None;
        }
        if (playing() && data.r.game == Claw) {
            const float tgtOpen = data.r.claw == 2 ? 0.f : (data.r.claw == 1 ? 0.72f : 1.f);
            clawOpenAnim += (tgtOpen - clawOpenAnim) * std::min(1.f, dt * 14.f);
        }
        if (held && !waitForRelease) {
            holdAge += dt;
            if (holdAge >= .20f) feedTapCandidate = false;
        }
        if (!playing() || saveReadOnly) return;
        checkpoint += dt;
        if (checkpoint >= 15) mark();
        while (dt > 0 && playing()) {
            float slice = std::min(.016f, dt);
            step(slice);
            dt -= slice;
        }
    }
    void touch(bool down, int x, int y, Scene &scene);
    void draw(uint16_t *p, const Scene &s) const;
};

// Shared edge-aware foreground synchronization for sunrise/alarm overlay (B03).
// Returns true when Park is obscured by sunrise pre-wake or active alarm.
inline bool syncParkWithForeground(Park &park, const Scene &scene, bool &wasObscured) {
    const bool obscured =
        park.active() && !parkIsForegroundVisible(park.active(), scene.sunriseWakeNeeded(), scene.isAlarmRinging());
    if (obscured && !wasObscured) {
        if (park.playing()) park.pause();
        park.armReleaseGuard();
        park.tilt.reset();
    } else if (!obscured && wasObscured && park.active()) {
        // Require a fresh release after sunrise/alarm overlay clears before accepting Park clicks.
        park.armReleaseGuard();
        park.tilt.reset();
    }
    wasObscured = obscured;
    return obscured;
}

// Shared production touch dispatcher for Park / Sunrise / Alarm foreground arbitration (B03).
// Returns true if the touch event was consumed (Alarm dismiss, Sunrise block, or visible Park).
inline bool dispatchParkForegroundTouch(Park &park, Scene &scene, bool down, bool freshPress, int x, int y,
                                        bool shutdownOverlay, bool &outDismissedAlarm) {
    outDismissedAlarm = false;
    const auto owner = resolveParkForeground(park.active(), scene.sunriseWakeNeeded(), scene.isAlarmRinging());
    if (owner == ForegroundOwner::AlarmOverlay) {
        if (freshPress) {
            scene.dismissAlarm();
            if (park.active()) park.armReleaseGuard();
            outDismissedAlarm = true;
        } else if (!down && park.active() && park.needsTouchRelease()) {
            park.touch(false, 0, 0, scene);
        }
        return true;
    }
    if (owner == ForegroundOwner::SunriseOverlay) {
        if (park.active()) {
            if (!down && park.needsTouchRelease()) {
                park.touch(false, 0, 0, scene);
            } else if (down) {
                park.armReleaseGuard();
            }
            return true; // Absorb touch while sunrise obscures hidden Park (never leak to Shop/Pause/etc.!).
        }
        return false; // No Park behind sunrise -> allow normal Aquarium interaction.
    }
    if (owner == ForegroundOwner::Park) {
        if (shutdownOverlay) {
            if (down) park.armReleaseGuard();
            else if (park.needsTouchRelease()) park.touch(false, 0, 0, scene);
            return true;
        }
        park.touch(down, x, y, scene);
        return true;
    }
    return false;
}
} // namespace park
} // namespace aquarium
