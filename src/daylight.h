#pragma once
#include <stdint.h>
#include <cmath>

namespace aquarium {
struct SkyAtmosphere {
    float daylight = 1.0f;   // 0=night, 1=bright noon
    float warmGlow = 0.0f;   // 0=cool aqua, 1=rich coral-peach sunset/dawn glow
    bool naturalNight = false;
};

inline uint8_t encodeBcd(uint8_t value) {
    return static_cast<uint8_t>(((value / 10) << 4) | (value % 10));
}

// Strict BCD decoder: rejects invalid high or low nibbles (>= 0xA).
inline int decodeBcdStrict(uint8_t bcd) {
    const uint8_t hi = static_cast<uint8_t>((bcd >> 4) & 0x0fu);
    const uint8_t lo = static_cast<uint8_t>(bcd & 0x0fu);
    return (hi <= 9u && lo <= 9u) ? int(hi * 10u + lo) : -1;
}

inline uint8_t daysInGregorianMonth(uint16_t year, uint8_t month) {
    if (month < 1u || month > 12u) return 0u;
    static constexpr uint8_t kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2u && ((year % 4u == 0u && year % 100u != 0u) || (year % 400u == 0u))) return 29u;
    return kDays[month - 1u];
}

// PCF85063A, registers 0x04 through 0x06, in 24-hour mode.
inline int clockMinutes(uint8_t seconds, uint8_t minutes, uint8_t hours) {
    if (seconds & 0x80u) return -1; // Oscillator-stop flag: time isn't trusted.
    const int sec = decodeBcdStrict(seconds & 0x7fu);
    const int minute = decodeBcdStrict(minutes & 0x7fu);
    const int hour = decodeBcdStrict(hours & 0x3fu);
    if (sec < 0 || sec > 59 || minute < 0 || minute > 59 || hour < 0 || hour > 23) return -1;
    return hour * 60 + minute;
}

inline float daylightForClock(int minutes) {
    if (minutes < 0) return 1.0f;
    if (minutes < 6 * 60 || minutes >= 20 * 60) return 0.0f;
    if (minutes < 7 * 60) return (minutes - 6 * 60) / 60.0f;
    if (minutes >= 19 * 60) return (20 * 60 - minutes) / 60.0f;
    return 1.0f;
}

// Rich 4-phase natural sky curve:
//   06:00-08:30 Dawn (soft golden morning mist)
//   08:30-16:30 Noon (crisp sunny aqua)
//   16:30-19:00 Sunset (cozy coral-peach golden hour)
//   19:00-06:00 Night (deep starry ocean)
inline SkyAtmosphere skyForClock(int minutes) {
    if (minutes < 0) return {1.0f, 0.0f, false};
    minutes %= 1440;
    if (minutes < 360 || minutes >= 1140) return {0.0f, 0.0f, true};
    if (minutes < 510) {
        const float t = float(minutes - 360) / 150.0f;
        return {0.60f + 0.40f * t, 0.65f * (1.0f - t), false};
    }
    if (minutes < 990) return {1.0f, 0.0f, false};
    const float t = float(minutes - 990) / 150.0f;
    const float sunsetArc = std::sin(t * 3.1415926f);
    return {1.0f - 0.45f * t, sunsetArc, false};
}

// v22.1 True 4-phase sea-window discriminator: Morning Dawn (06:00-09:00) gets airy champagne-gold mist
// instead of evening coral-red sunset!
inline bool isMorningDawnPhase(int minutes) {
    if (minutes < 0) return false;
    const int m = ((minutes % 1440) + 1440) % 1440;
    return m >= 360 && m < 540;
}

// v22.1 Late-night ear-care window (23:00-06:30): softens accidental nightstand interaction SFX by ~26%!
inline bool isLateNightEarCareHour(int minutes) {
    if (minutes < 0) return false;
    const int m = ((minutes % 1440) + 1440) % 1440;
    return m >= 1380 || m < 390;
}

struct CalendarDate {
    uint16_t year = 0; // e.g. 2026; 0 = unset/invalid
    uint8_t month = 0; // 1..12
    uint8_t day = 0;   // 1..daysInGregorianMonth(year, month)
    bool valid() const {
        if (year < 2024u || year > 2099u || month < 1u || month > 12u || day < 1u) return false;
        return day <= daysInGregorianMonth(year, month);
    }
    uint32_t code() const { return valid() ? (uint32_t(year) * 10000u + uint32_t(month) * 100u + uint32_t(day)) : 0u; }
};

// PCF85063A registers 0x07 (Days), 0x09 (Months), 0x0A (Years 00..99).
inline CalendarDate decodeRtcDate(uint8_t dayBcd, uint8_t monthBcd, uint8_t yearBcd) {
    const int d = decodeBcdStrict(dayBcd & 0x3fu);
    const int m = decodeBcdStrict(monthBcd & 0x1fu);
    const int y = decodeBcdStrict(yearBcd);
    if (d < 1 || d > 31 || m < 1 || m > 12 || y < 24 || y > 99) return {};
    const CalendarDate cd{static_cast<uint16_t>(2000 + y), static_cast<uint8_t>(m), static_cast<uint8_t>(d)};
    return cd.valid() ? cd : CalendarDate{};
}

// B21: Atomic PCF85063A date+time snapshot. Valid ONLY when I2C read succeeded, Control_1 is running
// in 24h normal mode (STOP=0, 12_24=0, EXT_TEST=0), OS=0, all 6 BCD fields are strictly valid, and
// the decoded date is a real Gregorian calendar date in 2024..2099.
struct RtcSnapshot {
    bool valid = false;
    CalendarDate date{};
    uint8_t hour = 0;
    uint8_t minute = 0;
    uint8_t second = 0;
    int minutes = -1;
};

inline RtcSnapshot decodePcf85063Snapshot(bool i2cReadOk, uint8_t control1, const uint8_t dt[7]) {
    RtcSnapshot snap{};
    if (!i2cReadOk || !dt) return snap;
    // Control_1: bit7 EXT_TEST, bit5 STOP, bit1 12_24 (must all be 0 for normal running 24h mode).
    if ((control1 & 0xA2u) != 0u) return snap;
    // Seconds register bit7 = OS (oscillator stop / integrity compromised).
    if ((dt[0] & 0x80u) != 0u) return snap;
    const int sec = decodeBcdStrict(dt[0] & 0x7fu);
    const int min = decodeBcdStrict(dt[1] & 0x7fu);
    const int hr = decodeBcdStrict(dt[2] & 0x3fu);
    if (sec < 0 || sec > 59 || min < 0 || min > 59 || hr < 0 || hr > 23) return snap;
    const CalendarDate d = decodeRtcDate(dt[3], dt[5], dt[6]);
    if (!d.valid()) return snap;
    snap.valid = true;
    snap.date = d;
    snap.hour = static_cast<uint8_t>(hr);
    snap.minute = static_cast<uint8_t>(min);
    snap.second = static_cast<uint8_t>(sec);
    snap.minutes = hr * 60 + min;
    return snap;
}

// Gregorian date -> Julian Day Number (valid for all CalendarDate years 2024..2099).
inline int32_t julianDayNumber(const CalendarDate &date) {
    if (!date.valid()) return 0;
    const int32_t a = (14 - int32_t(date.month)) / 12;
    const int32_t y = int32_t(date.year) + 4800 - a;
    const int32_t m = int32_t(date.month) + 12 * a - 3;
    return int32_t(date.day) + (153 * m + 2) / 5 + 365 * y + y / 4 - y / 100 + y / 400 - 32045;
}

// Astronomical lunar phase in [0.0, 1.0): 0.0=New Moon, 0.25=First Quarter, 0.50=Full Moon, 0.75=Last Quarter.
// Falls back to a graceful waxing crescent (0.22) if date is not yet synced.
inline float lunarPhaseForDate(const CalendarDate &date) {
    if (!date.valid()) return 0.22f;
    constexpr float SynodicMonth = 29.530588853f;
    const float daysSinceRef = float(julianDayNumber(date) - 2451550) - 0.093f;
    float p = std::fmod(daysSinceRef / SynodicMonth, 1.0f);
    if (p < 0.0f) p += 1.0f;
    return p;
}

// True on lunar Full Moon nights (approx. lunar days 14..16, phase within +-0.055 of 0.50).
inline bool isFullMoonPhase(float phase) {
    return std::fabs(phase - 0.50f) <= 0.055f;
}

// Sakamoto weekday short label ("SUN".."SAT") for any valid Gregorian calendar date.
inline const char *weekdayShort(uint16_t year, uint8_t month, uint8_t day) {
    static constexpr uint8_t kSakamoto[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    static constexpr const char *kWeekday[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    if (month < 1 || month > 12 || day < 1 || day > 31) return "";
    int sy = int(year);
    if (month < 3) --sy;
    const int wIdx = (sy + sy / 4 - sy / 100 + sy / 400 + int(kSakamoto[month - 1]) + int(day)) % 7;
    return kWeekday[(wIdx + 7) % 7];
}

enum class SeasonKind : uint8_t {
    Spring = 0, // Mar..May -> floating petals & lively sprouts
    Summer = 1, // Jun..Aug -> bright sunbeams & lively micro-bubbles
    Autumn = 2, // Sep..Nov -> drifting crimson/amber maple leaves on waterline
    Winter = 3, // Dec..Feb -> gentle floating ice-blue snow crystals
};

inline SeasonKind seasonForDate(const CalendarDate &date) {
    if (!date.valid()) return SeasonKind::Summer;
    if (date.month >= 3 && date.month <= 5) return SeasonKind::Spring;
    if (date.month >= 6 && date.month <= 8) return SeasonKind::Summer;
    if (date.month >= 9 && date.month <= 11) return SeasonKind::Autumn;
    return SeasonKind::Winter;
}

enum class HolidayKind : uint8_t {
    None = 0,
    Christmas = 1,      // Dec 20..27 -> Santa mini-hat & warm gold sparkles
    NewYear = 2,        // Dec 31..Jan 3 -> Festive champagne-gold & rose sparkles
    SpringFestival = 3, // Lunar Jan 1..8 -> Glowing red lantern reflections
    MidAutumn = 4,      // Lunar Aug 14..16 -> Golden Super Full Moon reflection
};

inline HolidayKind holidayForDate(const CalendarDate &date) {
    if (!date.valid()) return HolidayKind::None;
    if (date.month == 12 && date.day >= 20 && date.day <= 27) return HolidayKind::Christmas;
    if ((date.month == 12 && date.day == 31) || (date.month == 1 && date.day <= 3)) return HolidayKind::NewYear;
    const int32_t jdn = julianDayNumber(date);
    // Exact Chinese New Year (Lunar 1/1) & Mid-Autumn (Lunar 8/15) dates for 2025..2032.
    static constexpr CalendarDate cnyDates[] = {
        {2025, 1, 29}, {2026, 2, 17}, {2027, 2, 6},  {2028, 1, 26},
        {2029, 2, 13}, {2030, 2, 3},  {2031, 1, 23}, {2032, 2, 11},
    };
    for (const auto &cny : cnyDates) {
        const int32_t diff = jdn - julianDayNumber(cny);
        if (diff >= -1 && diff <= 7) return HolidayKind::SpringFestival;
    }
    static constexpr CalendarDate midAutumnDates[] = {
        {2025, 10, 6}, {2026, 9, 25}, {2027, 9, 15}, {2028, 10, 3},
        {2029, 9, 22}, {2030, 9, 12}, {2031, 10, 1}, {2032, 9, 19},
    };
    for (const auto &ma : midAutumnDates) {
        const int32_t diff = jdn - julianDayNumber(ma);
        if (diff >= -1 && diff <= 1) return HolidayKind::MidAutumn;
    }
    return HolidayKind::None;
}

enum class WeatherKind : uint8_t {
    Unknown = 0,
    Clear = 1,
    Cloudy = 2,
    Rain = 3,
    Snow = 4,
    Windy = 5,
};

enum class WeatherOverride : uint8_t {
    Auto = 0,
    Clear = 1,
    Rain = 2,
    Snow = 3,
    Windy = 4,
};
constexpr uint8_t WeatherOverrideCount = 5;

// Map Open-Meteo WMO weather interpretation codes (+ optional wind_speed_10m km/h) to clean aquarium weather categories.
inline WeatherKind weatherKindFromWmo(int wmo, float windKmh = 0.0f) {
    if (wmo < 0) return WeatherKind::Unknown;
    if ((wmo >= 71 && wmo <= 77) || wmo == 85 || wmo == 86) return WeatherKind::Snow;
    if (wmo >= 51) return WeatherKind::Rain;
    if (windKmh >= 24.0f) return WeatherKind::Windy;
    if (wmo <= 1) return WeatherKind::Clear;
    if (wmo <= 48) return WeatherKind::Cloudy;
    return WeatherKind::Cloudy;
}
}
