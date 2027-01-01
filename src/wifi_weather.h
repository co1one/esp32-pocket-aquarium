#pragma once
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <algorithm>
#include <atomic>
#include "scene.h"
#include "time_utils.h"
#ifdef ARDUINO
#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <time.h>
#include <esp_sntp.h>
#endif

namespace aquarium {

// Pure C++ host-testable HTML attribute/body escaper (preserves apostrophes & ampersands in SSIDs like "Chaoyi's iPhone"!)
inline size_t appendHtmlEscaped(const char *src, char *out, size_t outCap) {
    if (!out || outCap == 0) return 0;
    size_t pos = 0;
    if (!src) { out[0] = '\0'; return 0; }
    for (size_t i = 0; src[i] != '\0'; ++i) {
        const char *rep = nullptr;
        switch (src[i]) {
            case '&':  rep = "&amp;"; break;
            case '<':  rep = "&lt;"; break;
            case '>':  rep = "&gt;"; break;
            case '"':  rep = "&quot;"; break;
            case '\'': rep = "&#39;"; break;
            default: break;
        }
        if (rep) {
            const size_t rlen = std::strlen(rep);
            if (pos + rlen >= outCap) break;
            std::memcpy(out + pos, rep, rlen);
            pos += rlen;
        } else {
            if (pos + 1 >= outCap) break;
            out[pos++] = src[i];
        }
    }
    out[pos] = '\0';
    return pos;
}

// Pure C++ 2-slot Dual Wi-Fi memory rotator: saving a new SSID promotes it to slot 1
// and safely preserves the previous SSID in backup slot 2 (e.g., Home Wi-Fi + Mobile Hotspot)!
inline void rotateDualWifiCredentials(char *primarySsid, size_t ssidCap, char *primaryPass, size_t passCap,
                                      char *backupSsid, char *backupPass,
                                      const char *newSsid, const char *newPass) {
    if (!primarySsid || !primaryPass || !newSsid || !newSsid[0] || ssidCap < 2 || passCap < 2) return;
    if (backupSsid && backupPass && primarySsid[0] && std::strcmp(primarySsid, newSsid) != 0) {
        std::strncpy(backupSsid, primarySsid, ssidCap - 1);
        backupSsid[ssidCap - 1] = '\0';
        std::strncpy(backupPass, primaryPass, passCap - 1);
        backupPass[passCap - 1] = '\0';
    }
    std::strncpy(primarySsid, newSsid, ssidCap - 1);
    primarySsid[ssidCap - 1] = '\0';
    if (newPass) {
        std::strncpy(primaryPass, newPass, passCap - 1);
        primaryPass[passCap - 1] = '\0';
    } else {
        primaryPass[0] = '\0';
    }
}

struct NetSyncResult {
    bool connected = false;
    bool hasTime = false;
    bool hasWeather = false;
    uint16_t year = 0;
    uint8_t month = 0, day = 0, hour = 0, minute = 0, second = 0;
    int8_t tempC = Scene::InvalidTempC;
    WeatherKind weather = WeatherKind::Unknown;
    bool hasDaily = false;
    int8_t tempMinC = Scene::InvalidTempC;
    int8_t tempMaxC = Scene::InvalidTempC;
    int8_t rainProbPct = -1;
    int64_t utcEpoch = 0;
    int32_t tzOffsetSec = 8 * 3600;
    bool hasTzOffset = false;
    bool timeFromHttpDate = false;
};

constexpr int64_t MinValidUnixEpoch = 1704067200LL; // 2024-01-01 00:00:00 UTC

// Pure helper to extract a JSON numeric field right after `"key":` (handles both scalar and `[first]` arrays!).
inline bool parseJsonNumber(const char *json, const char *key, float &out) {
    if (!json || !key) return false;
    const char *p = strstr(json, key);
    if (!p) return false;
    p += strlen(key);
    while (*p == ' ' || *p == ':' || *p == '"' || *p == '[') ++p;
    char *end = nullptr;
    const float v = strtof(p, &end);
    if (!end || end == p || !std::isfinite(v)) return false;
    out = v;
    return true;
}

inline int32_t clampTzOffsetSec(int32_t sec, int32_t fallback = 8 * 3600) {
    return (sec >= -43200 && sec <= 50400) ? sec : fallback;
}

inline bool parseTimezoneOffsetFromJson(const char *json, const char *key, int32_t &tzOffsetOut) {
    float raw = 0.0f;
    if (!parseJsonNumber(json, key, raw)) return false;
    const int32_t sec = static_cast<int32_t>(std::round(raw));
    if (sec < -43200 || sec > 50400) return false;
    tzOffsetOut = sec;
    return true;
}

inline bool isValidCivilDate(uint16_t year, uint8_t month, uint8_t day) {
    if (year < 2024 || year > 2099 || month < 1 || month > 12 || day < 1) return false;
    static constexpr uint8_t kDaysInMonth[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    uint8_t maxD = kDaysInMonth[month - 1];
    if (month == 2 && ((year % 4u == 0u && year % 100u != 0u) || (year % 400u == 0u))) maxD = 29;
    return day <= maxD;
}

// Pure Gregorian <-> Unix epoch conversion (Howard Hinnant algorithm; immune to 32-bit time_t & POSIX TZ sign bugs!).
inline int64_t unixEpochFromCivil(uint16_t year, uint8_t month, uint8_t day,
                                  uint8_t hour, uint8_t minute, uint8_t second) {
    int64_t yr = int64_t(year) - (month <= 2 ? 1 : 0);
    const int64_t era = (yr >= 0 ? yr : yr - 399) / 400;
    const uint32_t yoe = static_cast<uint32_t>(yr - era * 400);
    const uint32_t doy = (153u * (uint32_t(month) + (month > 2 ? static_cast<uint32_t>(-3) : 9u)) + 2u) / 5u
                       + uint32_t(day) - 1u;
    const uint32_t doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    const int64_t days = era * 146097 + static_cast<int64_t>(doe) - 719468;
    return days * 86400LL + int64_t(hour) * 3600LL + int64_t(minute) * 60LL + int64_t(second);
}

inline bool civilFromUnixEpoch(int64_t unixSec, uint16_t &year, uint8_t &month, uint8_t &day,
                               uint8_t &hour, uint8_t &minute, uint8_t &second) {
    int64_t days = unixSec / 86400LL;
    int64_t rem = unixSec % 86400LL;
    if (rem < 0) {
        rem += 86400LL;
        --days;
    }
    const int64_t z = days + 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const uint32_t doe = static_cast<uint32_t>(z - era * 146097);
    const uint32_t yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    int64_t y = static_cast<int64_t>(yoe) + era * 400;
    const uint32_t doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    const uint32_t mp = (5u * doy + 2u) / 153u;
    const uint32_t d = doy - (153u * mp + 2u) / 5u + 1u;
    const uint32_t m = mp + (mp < 10u ? 3u : static_cast<uint32_t>(-9));
    y += (m <= 2u) ? 1 : 0;
    if (y < 2024 || y > 2099) return false;
    year = static_cast<uint16_t>(y);
    month = static_cast<uint8_t>(m);
    day = static_cast<uint8_t>(d);
    hour = static_cast<uint8_t>(rem / 3600LL);
    minute = static_cast<uint8_t>((rem % 3600LL) / 60LL);
    second = static_cast<uint8_t>(rem % 60LL);
    return true;
}

// Parses standard RFC-7231 / IMF-fixdate HTTP Date header (e.g. "Wed, 24 Dec 2026 07:15:30 GMT") to UTC Unix epoch.
inline bool parseHttpDateToUtcEpoch(const char *dateHdr, int64_t &utcEpochOut) {
    if (!dateHdr || !dateHdr[0]) return false;
    const char *p = dateHdr;
    if (const char *comma = std::strchr(p, ',')) p = comma + 1;
    auto skipWs = [&]() { while (*p == ' ' || *p == '\t') ++p; };
    auto parseUInt = [&](int minDigits, int maxDigits, int &valOut) -> bool {
        int v = 0, n = 0;
        while (*p >= '0' && *p <= '9' && n < maxDigits) {
            v = v * 10 + (*p - '0');
            ++p;
            ++n;
        }
        if (n < minDigits) return false;
        valOut = v;
        return true;
    };
    auto lowerAscii = [](char c) -> char {
        return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    };
    skipWs();
    int d = 0, y = 0, hh = 0, mm = 0, ss = 0;
    if (!parseUInt(1, 2, d)) return false;
    skipWs();
    if (!p[0] || !p[1] || !p[2]) return false;
    const char m3[4] = {lowerAscii(p[0]), lowerAscii(p[1]), lowerAscii(p[2]), '\0'};
    static constexpr const char *kMonths[12] = {
        "jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec"
    };
    int mon = 0;
    for (int i = 0; i < 12; ++i) {
        if (std::strcmp(m3, kMonths[i]) == 0) { mon = i + 1; break; }
    }
    if (mon == 0) return false;
    p += 3;
    skipWs();
    if (!parseUInt(4, 4, y)) return false;
    skipWs();
    if (!parseUInt(2, 2, hh) || *p != ':') return false;
    ++p;
    if (!parseUInt(2, 2, mm) || *p != ':') return false;
    ++p;
    if (!parseUInt(2, 2, ss)) return false;
    if (ss == 60) ss = 59; // leap-second safe clamp
    if (!isValidCivilDate(static_cast<uint16_t>(y), static_cast<uint8_t>(mon), static_cast<uint8_t>(d)) ||
        hh < 0 || hh > 23 || mm < 0 || mm > 59 || ss < 0 || ss > 59) {
        return false;
    }
    const int64_t ep = unixEpochFromCivil(static_cast<uint16_t>(y), static_cast<uint8_t>(mon),
                                          static_cast<uint8_t>(d), static_cast<uint8_t>(hh),
                                          static_cast<uint8_t>(mm), static_cast<uint8_t>(ss));
    if (ep < MinValidUnixEpoch) return false;
    utcEpochOut = ep;
    return true;
}

#ifdef ARDUINO

// One-shot zero-standby-power Wi-Fi sync: connects briefly, fetches fresh SNTP UTC date/time
// (with automatic HTTP Date: header fallback if UDP 123 is blocked!) + auto-detected local timezone
// + real outdoor temperature & WMO weather via IP geolocation + Open-Meteo, then turns Wi-Fi OFF!
inline NetSyncResult syncNtpAndWeather(const char *ssid, const char *pass,
                                       void (*tickCb)() = nullptr, uint32_t connectTimeoutMs = 9500,
                                       const std::atomic<bool> *cancelFlag = nullptr,
                                       int32_t defaultTzOffsetSec = 8 * 3600) {
    NetSyncResult res{};
    res.tzOffsetSec = clampTzOffsetSec(defaultTzOffsetSec);
    const auto cancelled = [&]() { return cancelFlag && cancelFlag->load(std::memory_order_acquire); };
    if (!ssid || !ssid[0] || cancelled()) return res;

    WiFi.persistent(false);
    WiFi.disconnect(false, false);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false); // Disable modem sleep during brief sync burst for snappy DHCP/NTP/HTTP
    WiFi.setAutoReconnect(false);
    const char *effPass = (pass && pass[0]) ? pass : nullptr;
    WiFi.begin(ssid, effPass);
    const uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && !cancelled() && millis() - t0 < connectTimeoutMs) {
        if (tickCb) tickCb();
        delay(100);
    }
    if (cancelled() || WiFi.status() != WL_CONNECTED) {
        esp_sntp_stop();
        WiFi.disconnect(true, false);
        WiFi.mode(WIFI_OFF);
        return res;
    }
    // Wait briefly for DHCP IP & DNS route to settle before launching SNTP/HTTP!
    const uint32_t ipT0 = millis();
    while (WiFi.localIP() == IPAddress(0, 0, 0, 0) && !cancelled() && millis() - ipT0 < 1500UL) {
        if (tickCb) tickCb();
        delay(50);
    }
    if (cancelled() || WiFi.localIP() == IPAddress(0, 0, 0, 0)) {
        esp_sntp_stop();
        WiFi.disconnect(true, false);
        WiFi.mode(WIFI_OFF);
        return res;
    }
    delay(150);
    res.connected = true;

    // 1. Fresh SNTP UTC query (stop any stale SNTP timer + reset sync status so we NEVER trust an old clock!).
    esp_sntp_stop();
    sntp_set_sync_status(SNTP_SYNC_STATUS_RESET);
    configTime(0, 0, "ntp.aliyun.com", "ntp.tencent.com", "cn.pool.ntp.org");
    bool ntpFresh = false;
    for (int tries = 0; tries < 16 && !cancelled(); ++tries) {
        if (tickCb) tickCb();
        if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
            const int64_t ep = static_cast<int64_t>(time(nullptr));
            if (ep >= MinValidUnixEpoch) {
                ntpFresh = true;
                break;
            }
        }
        delay(280);
    }

    // Helper to capture RFC-7231 HTTP Date: header from any response (zero extra round-trips!).
    int64_t httpUtcEpoch = 0;
    uint32_t httpUtcCaptureMs = 0;
    static const char *kDateHeaders[] = {"Date"};
    auto captureHttpDate = [&](HTTPClient &http) {
        if (httpUtcEpoch > 0) return;
        const String hdr = http.header("Date");
        int64_t parsed = 0;
        if (hdr.length() >= 20 && parseHttpDateToUtcEpoch(hdr.c_str(), parsed)) {
            httpUtcEpoch = parsed;
            httpUtcCaptureMs = millis();
        }
    };

    // 2. Real outdoor temperature, WMO weather & local timezone offset via plain-HTTP geolocation + Open-Meteo.
    float lat = 0.0f, lon = 0.0f;
    bool hasGeo = false;
    if (!cancelled()) {
        HTTPClient http;
        http.setConnectTimeout(3000);
        http.setTimeout(3500);
        if (http.begin("http://ip-api.com/json/?fields=status,lat,lon,offset")) {
            http.collectHeaders(kDateHeaders, 1);
            if (tickCb) tickCb();
            if (http.GET() == 200) {
                captureHttpDate(http);
                const String body = http.getString();
                if (parseJsonNumber(body.c_str(), "\"lat\"", lat) &&
                    parseJsonNumber(body.c_str(), "\"lon\"", lon)) {
                    hasGeo = true;
                }
                int32_t off = 0;
                if (parseTimezoneOffsetFromJson(body.c_str(), "\"offset\"", off)) {
                    res.tzOffsetSec = off;
                    res.hasTzOffset = true;
                }
            }
            http.end();
        }
    }
    if (!hasGeo && !cancelled()) {
        HTTPClient http;
        http.setConnectTimeout(3000);
        http.setTimeout(3500);
        if (http.begin("http://ipwho.is/")) {
            http.collectHeaders(kDateHeaders, 1);
            if (tickCb) tickCb();
            if (http.GET() == 200) {
                captureHttpDate(http);
                const String body = http.getString();
                if (parseJsonNumber(body.c_str(), "\"latitude\"", lat) &&
                    parseJsonNumber(body.c_str(), "\"longitude\"", lon)) {
                    hasGeo = true;
                }
                const char *tzObj = strstr(body.c_str(), "\"timezone\"");
                int32_t off = 0;
                if (tzObj && parseTimezoneOffsetFromJson(tzObj, "\"offset\"", off)) {
                    res.tzOffsetSec = off;
                    res.hasTzOffset = true;
                }
            }
            http.end();
        }
    }
    if (hasGeo && !cancelled()) {
        char url[300];
        snprintf(url, sizeof(url),
                 "http://api.open-meteo.com/v1/forecast?latitude=%.3f&longitude=%.3f"
                 "&current=temperature_2m,weather_code,wind_speed_10m"
                 "&daily=temperature_2m_max,temperature_2m_min,precipitation_probability_max&forecast_days=1&timezone=auto",
                 double(lat), double(lon));
        HTTPClient http;
        http.setConnectTimeout(3000);
        http.setTimeout(3500);
        if (http.begin(url)) {
            http.collectHeaders(kDateHeaders, 1);
            if (tickCb) tickCb();
            if (http.GET() == 200) {
                captureHttpDate(http);
                const String body = http.getString();
                int32_t off = 0;
                if (parseTimezoneOffsetFromJson(body.c_str(), "\"utc_offset_seconds\"", off)) {
                    res.tzOffsetSec = off;
                    res.hasTzOffset = true;
                }
                const char *cur = strstr(body.c_str(), "\"current\"");
                float tempF = 0.0f, wmoF = -1.0f, windF = 0.0f;
                if (cur && parseJsonNumber(cur, "\"temperature_2m\"", tempF)) {
                    res.tempC = static_cast<int8_t>(std::max(-60.0f, std::min(65.0f, std::round(tempF))));
                    parseJsonNumber(cur, "\"weather_code\"", wmoF);
                    parseJsonNumber(cur, "\"wind_speed_10m\"", windF);
                    res.weather = weatherKindFromWmo(int(std::round(wmoF)), windF);
                    res.hasWeather = true;
                }
                const char *dly = strstr(body.c_str(), "\"daily\"");
                float maxF = 0.0f, minF = 0.0f, rainF = -1.0f;
                if (dly && parseJsonNumber(dly, "\"temperature_2m_max\"", maxF) &&
                    parseJsonNumber(dly, "\"temperature_2m_min\"", minF)) {
                    res.tempMaxC = static_cast<int8_t>(std::max(-60.0f, std::min(65.0f, std::round(maxF))));
                    res.tempMinC = static_cast<int8_t>(std::max(-60.0f, std::min(65.0f, std::round(minF))));
                    if (res.tempMinC > res.tempMaxC) std::swap(res.tempMinC, res.tempMaxC);
                    if (parseJsonNumber(dly, "\"precipitation_probability_max\"", rainF)) {
                        res.rainProbPct = static_cast<int8_t>(std::max(0.0f, std::min(100.0f, std::round(rainF))));
                    }
                    res.hasDaily = true;
                }
            }
            http.end();
        }
    }

    // 3. Re-check late-arriving SNTP reply; if UDP 123 is blocked and HTTP Date wasn't seen yet, run a fast HEAD fallback!
    if (!ntpFresh && sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
        const int64_t ep = static_cast<int64_t>(time(nullptr));
        if (ep >= MinValidUnixEpoch) ntpFresh = true;
    }
    if (!ntpFresh && httpUtcEpoch <= 0 && !cancelled()) {
        static constexpr const char *kDateFallbackUrls[] = {
            "http://www.baidu.com/",
            "http://captive.apple.com/hotspot-detect.html",
        };
        for (const char *fbUrl : kDateFallbackUrls) {
            if (httpUtcEpoch > 0 || cancelled()) break;
            HTTPClient http;
            http.setConnectTimeout(2200);
            http.setTimeout(2500);
            if (http.begin(fbUrl)) {
                http.collectHeaders(kDateHeaders, 1);
                if (tickCb) tickCb();
                const int code = http.sendRequest("HEAD");
                if (code > 0) captureHttpDate(http);
                http.end();
            }
        }
    }

    // Convert authoritative UTC epoch + local tzOffsetSec to Gregorian local date/time (no POSIX TZ sign trap!).
    int64_t bestUtc = 0;
    bool usedHttpFallback = false;
    if (ntpFresh) {
        bestUtc = static_cast<int64_t>(time(nullptr));
    } else if (httpUtcEpoch >= MinValidUnixEpoch) {
        bestUtc = httpUtcEpoch + static_cast<int64_t>((millis() - httpUtcCaptureMs) / 1000UL);
        usedHttpFallback = true;
    }
    if (bestUtc >= MinValidUnixEpoch) {
        const int64_t localSec = bestUtc + static_cast<int64_t>(res.tzOffsetSec);
        if (civilFromUnixEpoch(localSec, res.year, res.month, res.day, res.hour, res.minute, res.second)) {
            res.hasTime = true;
            res.utcEpoch = bestUtc;
            res.timeFromHttpDate = usedHttpFallback;
        }
    }

    // 4. Stop SNTP cleanly and immediately power down Wi-Fi radio so normal aquarium standby draws 0 mA Wi-Fi!
    esp_sntp_stop();
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);
    return res;
}

// v21.0 Dual-Wi-Fi Auto-Fallback sync: tries Primary Wi-Fi first, seamlessly falls back to Backup Wi-Fi (e.g., Home + Hotspot)!
inline NetSyncResult syncNtpAndWeatherDual(const char *primarySsid, const char *primaryPass,
                                           const char *backupSsid, const char *backupPass,
                                           void (*tickCb)() = nullptr, uint32_t timeoutMs = 9500,
                                           std::atomic<bool> *cancelFlag = nullptr, bool *usedBackupOut = nullptr,
                                           int32_t defaultTzOffsetSec = 8 * 3600) {
    if (usedBackupOut) *usedBackupOut = false;
    NetSyncResult res{};
    res.tzOffsetSec = clampTzOffsetSec(defaultTzOffsetSec);
    if (primarySsid && primarySsid[0]) {
        res = syncNtpAndWeather(primarySsid, primaryPass, tickCb, timeoutMs, cancelFlag, defaultTzOffsetSec);
    }
    const bool cancelled = (cancelFlag && cancelFlag->load(std::memory_order_acquire));
    if (!res.connected && !cancelled && backupSsid && backupSsid[0] &&
        (!primarySsid || strcmp(backupSsid, primarySsid) != 0)) {
        const uint32_t bTimeout = timeoutMs > 7500 ? 7500 : timeoutMs;
        res = syncNtpAndWeather(backupSsid, backupPass, tickCb, bTimeout, cancelFlag, defaultTzOffsetSec);
        if (res.connected && usedBackupOut) *usedBackupOut = true;
    }
    return res;
}

// On-demand SoftAP Captive Portal ("Aquarium-WiFi" at 192.168.4.1) with 1-tap nearby Wi-Fi scan picker!
inline bool runWifiConfigPortal(char *outSsid, size_t ssidCap, char *outPass, size_t passCap,
                                void (*tickCb)() = nullptr, bool (*cancelCb)() = nullptr,
                                uint32_t timeoutMs = 180000, const char *backupSsid = nullptr) {
    if (!outSsid || !outPass || ssidCap < 2 || passCap < 2) return false;
    WiFi.persistent(false);
    WiFi.disconnect(true, false);
    // Quick pre-scan of nearby 2.4GHz networks (~1.2s) so user can 1-tap select SSID instead of typing!
    struct ScannedNet { String ssid; int32_t rssi; };
    ScannedNet nets[8]{};
    int netCount = 0;
    WiFi.mode(WIFI_STA);
    if (tickCb) tickCb();
    const int found = WiFi.scanNetworks(false, false, false, 160);
    if (found > 0) {
        for (int i = 0; i < found && netCount < 8; ++i) {
            String s = WiFi.SSID(i);
            s.trim();
            if (s.length() == 0 || s.length() > 36) continue;
            bool dup = false;
            for (int j = 0; j < netCount; ++j) if (nets[j].ssid == s) { dup = true; break; }
            if (dup) continue;
            nets[netCount++] = {s, WiFi.RSSI(i)};
        }
        for (int a = 0; a < netCount; ++a) {
            for (int b = a + 1; b < netCount; ++b) {
                if (nets[b].rssi > nets[a].rssi) std::swap(nets[a], nets[b]);
            }
        }
    }
    WiFi.scanDelete();
    if (tickCb) tickCb();

    WiFi.mode(WIFI_AP);
    if (!WiFi.softAP("Aquarium-WiFi")) {
        WiFi.mode(WIFI_OFF);
        return false;
    }
    delay(150);
    const IPAddress apIP = WiFi.softAPIP();
    DNSServer dns;
    dns.start(53, "*", apIP);
    WebServer server(80);

    bool saved = false;
    String curSsid(outSsid);
    String bakSsid(backupSsid ? backupSsid : "");
    auto appendEsc = [](String &dst, const String &src) {
        char esc[240];
        appendHtmlEscaped(src.c_str(), esc, sizeof(esc));
        dst += esc;
    };
    auto sendForm = [&]() {
        String html =
            "<!doctype html><html><head><meta charset='utf-8'>"
            "<meta name='viewport' content='width=device-width,initial-scale=1'>"
            "<title>口袋鱼缸 Wi-Fi 配网</title>"
            "<style>body{font-family:sans-serif;background:#e6f6f5;color:#272f4e;padding:20px;margin:0;}"
            ".card{max-width:360px;margin:0 auto;background:#fffaf0;border:2px solid #272f4e;border-radius:18px;padding:18px;}"
            "h2{margin:0 0 6px;text-align:center;}p{font-size:13px;color:#2c7080;text-align:center;margin:0 0 12px;}"
            ".nets{display:flex;flex-wrap:wrap;gap:6px;margin:0 0 12px;}"
            ".chip{padding:6px 10px;border:1.5px solid #272f4e;border-radius:99px;background:#eaf8fa;font-size:12.5px;font-weight:bold;color:#272f4e;cursor:pointer;}"
            "label{display:block;font-weight:bold;margin:8px 0 4px;font-size:13.5px;}"
            "input{width:100%;box-sizing:border-box;padding:10px 12px;border:2px solid #272f4e;border-radius:10px;font-size:15px;background:#fff;}"
            "button.go{width:100%;margin-top:16px;padding:12px;border:2px solid #272f4e;border-radius:12px;background:#8eddc2;color:#272f4e;font-size:15.5px;font-weight:bold;}"
            ".bak{margin-top:10px;font-size:12px;color:#5a7c88;text-align:center;}"
            "</style></head><body><div class='card'><h2>🐟 口袋鱼缸配网</h2>"
            "<p>支持双 Wi-Fi 记忆，平时关闭无线零耗电</p>";
        if (netCount > 0) {
            html += "<div class='nets'>";
            for (int i = 0; i < netCount; ++i) {
                const char *bars = nets[i].rssi >= -62 ? "▂▄▆" : (nets[i].rssi >= -76 ? "▂▄" : "▂");
                html += "<button type='button' class='chip' data-s='";
                appendEsc(html, nets[i].ssid);
                html += "' onclick=\"pick(this.getAttribute('data-s'))\">";
                html += bars;
                html += " ";
                appendEsc(html, nets[i].ssid);
                html += "</button>";
            }
            html += "</div>";
        }
        html +=
            "<form method='POST' action='/save'>"
            "<label>Wi-Fi / 热点名称 (SSID)</label>"
            "<input id='ssid' name='s' maxlength='38' required placeholder='轻点上方热点或手动输入' value='";
        appendEsc(html, curSsid);
        html +=
            "'><label>Wi-Fi 密码</label>"
            "<input id='pw' name='p' type='password' maxlength='64' placeholder='无密码可留空'>"
            "<button class='go' type='submit'>保存并立即同步</button></form>";
        if (bakSsid.length() > 0) {
            html += "<div class='bak'>已记住备用网络: ";
            appendEsc(html, bakSsid);
            html += "</div>";
        }
        html +=
            "<script>function pick(s){document.getElementById('ssid').value=s;document.getElementById('pw').focus();}</script>"
            "</div></body></html>";
        server.send(200, "text/html; charset=utf-8", html);
    };

    server.on("/", HTTP_GET, sendForm);
    server.on("/generate_204", HTTP_GET, sendForm);
    server.on("/hotspot-detect.html", HTTP_GET, sendForm);
    server.on("/fwlink", HTTP_GET, sendForm);
    server.on("/save", HTTP_POST, [&]() {
        String s = server.arg("s");
        String p = server.arg("p");
        s.trim();
        if (s.length() > 0) {
            strncpy(outSsid, s.c_str(), ssidCap - 1);
            outSsid[ssidCap - 1] = '\0';
            strncpy(outPass, p.c_str(), passCap - 1);
            outPass[passCap - 1] = '\0';
            saved = true;
            server.send(200, "text/html; charset=utf-8",
                        "<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'></head>"
                        "<body style='font-family:sans-serif;background:#e6f6f5;color:#272f4e;text-align:center;padding:40px;'>"
                        "<h2>✅ 已保存 Wi-Fi！</h2><p>小鱼缸正在自动同步时间与室外天气，您可以切回原网络啦。</p></body></html>");
        } else {
            sendForm();
        }
    });
    server.onNotFound([&]() {
        server.sendHeader("Location", String("http://") + apIP.toString() + "/", true);
        server.send(302, "text/plain", "");
    });
    server.begin();

    const uint32_t t0 = millis();
    ArmedTimestampMs savedAt{};
    while (!elapsedMs(millis(), t0, timeoutMs)) {
        dns.processNextRequest();
        server.handleClient();
        if (tickCb) tickCb();
        if (saved) {
            const uint32_t now = millis();
            if (!savedAt.isArmed()) savedAt.arm(now);
            else if (savedAt.hasElapsed(now, 700u)) break;
        } else if (cancelCb && cancelCb()) {
            break;
        }
        delay(20);
    }

    server.stop();
    dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    return saved;
}

#endif // ARDUINO
}
