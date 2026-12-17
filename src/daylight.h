#pragma once
#include <stdint.h>

namespace aquarium {
// PCF85063A, registers 0x04 through 0x06, in 24-hour mode.
inline int clockMinutes(uint8_t seconds, uint8_t minutes, uint8_t hours) {
    const auto decode = [](uint8_t bcd) {
        return (bcd & 15) <= 9 ? 10 * (bcd >> 4) + (bcd & 15) : 100;
    };
    if (seconds & 0x80) return -1; // Oscillator-stop flag: time isn't trusted.
    const int hour = decode(hours & 0x3f);
    const int minute = decode(minutes & 0x7f);
    if (hour > 23 || minute > 59 || decode(seconds) > 59) return -1;
    return hour * 60 + minute;
}

inline float daylightForClock(int minutes) {
    if (minutes < 0) return 1.0f;
    if (minutes < 6 * 60 || minutes >= 20 * 60) return 0.0f;
    if (minutes < 7 * 60) return (minutes - 6 * 60) / 60.0f;
    if (minutes >= 19 * 60) return (20 * 60 - minutes) / 60.0f;
    return 1.0f;
}
}
