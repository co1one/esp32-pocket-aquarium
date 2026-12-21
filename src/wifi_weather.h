#pragma once
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <algorithm>
#include "scene.h"
#ifdef ARDUINO
#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <time.h>
#endif

namespace aquarium {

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
};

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

#ifdef ARDUINO

// One-shot zero-standby-power Wi-Fi sync: connects briefly, fetches NTP UTC+8 date/time +
// real outdoor temperature & weather via IP geolocation + Open-Meteo, then turns Wi-Fi OFF!
inline NetSyncResult syncNtpAndWeather(const char *ssid, const char *pass,
                                       void (*tickCb)() = nullptr, uint32_t connectTimeoutMs = 9500,
                                       const volatile bool *cancelFlag = nullptr) {
    NetSyncResult res{};
    const auto cancelled = [&]() { return cancelFlag && *cancelFlag; };
    if (!ssid || !ssid[0] || cancelled()) return res;
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);
    WiFi.begin(ssid, pass ? pass : "");
    const uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && !cancelled() && millis() - t0 < connectTimeoutMs) {
        if (tickCb) tickCb();
        delay(120);
    }
    if (cancelled() || WiFi.status() != WL_CONNECTED) {
        WiFi.disconnect(true, false);
        WiFi.mode(WIFI_OFF);
        return res;
    }
    res.connected = true;

    // 1. Accurate NTP Beijing UTC+8 Date & Time.
    configTime(8 * 3600, 0, "ntp.aliyun.com", "ntp.tencent.com", "pool.ntp.org");
    struct tm tmNow{};
    for (int tries = 0; tries < 12 && !cancelled(); ++tries) {
        if (tickCb) tickCb();
        if (getLocalTime(&tmNow, 350) && tmNow.tm_year + 1900 >= 2024) {
            res.hasTime = true;
            res.year = static_cast<uint16_t>(tmNow.tm_year + 1900);
            res.month = static_cast<uint8_t>(tmNow.tm_mon + 1);
            res.day = static_cast<uint8_t>(tmNow.tm_mday);
            res.hour = static_cast<uint8_t>(tmNow.tm_hour);
            res.minute = static_cast<uint8_t>(tmNow.tm_min);
            res.second = static_cast<uint8_t>(tmNow.tm_sec);
            break;
        }
    }

    // 2. Real outdoor temperature & WMO weather via lightweight plain-HTTP IP geolocation + Open-Meteo.
    float lat = 0.0f, lon = 0.0f;
    bool hasGeo = false;
    if (!cancelled()) {
        HTTPClient http;
        http.setConnectTimeout(3000);
        http.setTimeout(3500);
        if (http.begin("http://ip-api.com/json/?fields=status,lat,lon")) {
            if (tickCb) tickCb();
            if (http.GET() == 200) {
                const String body = http.getString();
                if (parseJsonNumber(body.c_str(), "\"lat\"", lat) &&
                    parseJsonNumber(body.c_str(), "\"lon\"", lon)) {
                    hasGeo = true;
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
            if (tickCb) tickCb();
            if (http.GET() == 200) {
                const String body = http.getString();
                if (parseJsonNumber(body.c_str(), "\"latitude\"", lat) &&
                    parseJsonNumber(body.c_str(), "\"longitude\"", lon)) {
                    hasGeo = true;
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
            if (tickCb) tickCb();
            if (http.GET() == 200) {
                const String body = http.getString();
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

    // 3. Immediately power down Wi-Fi radio so normal aquarium standby draws 0 mA Wi-Fi!
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);
    return res;
}

// v21.0 Dual-Wi-Fi Auto-Fallback sync: tries Primary Wi-Fi first, seamlessly falls back to Backup Wi-Fi (e.g., Home + Hotspot)!
inline NetSyncResult syncNtpAndWeatherDual(const char *primarySsid, const char *primaryPass,
                                           const char *backupSsid, const char *backupPass,
                                           void (*tickCb)() = nullptr, uint32_t timeoutMs = 9500,
                                           volatile bool *cancelFlag = nullptr, bool *usedBackupOut = nullptr) {
    if (usedBackupOut) *usedBackupOut = false;
    NetSyncResult res{};
    if (primarySsid && primarySsid[0]) {
        res = syncNtpAndWeather(primarySsid, primaryPass, tickCb, timeoutMs, cancelFlag);
    }
    const bool cancelled = (cancelFlag && *cancelFlag);
    if (!res.connected && !cancelled && backupSsid && backupSsid[0] &&
        (!primarySsid || strcmp(backupSsid, primarySsid) != 0)) {
        const uint32_t bTimeout = timeoutMs > 6500 ? 6500 : timeoutMs;
        res = syncNtpAndWeather(backupSsid, backupPass, tickCb, bTimeout, cancelFlag);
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
        for (size_t i = 0; i < src.length(); ++i) {
            char c = src[i];
            if (c == '\'' || c == '"' || c == '<' || c == '>' || c == '&') continue;
            dst += c;
        }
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
                html += "<button type='button' class='chip' onclick=\"pick('";
                appendEsc(html, nets[i].ssid);
                html += "')\">";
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
    uint32_t savedAt = 0;
    while (millis() - t0 < timeoutMs) {
        dns.processNextRequest();
        server.handleClient();
        if (tickCb) tickCb();
        if (saved) {
            if (!savedAt) savedAt = millis();
            else if (millis() - savedAt >= 700) break;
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
