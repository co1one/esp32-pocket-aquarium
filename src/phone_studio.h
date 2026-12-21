#pragma once
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "progress_state.h"

namespace aquarium {

// Pure C++ host-testable 24-bit top-down Windows BMP encoder (zero heap alloc, streams 1 row at a time!).
constexpr size_t BmpHeaderSize = 54;

inline void encodeBmpHeader24(uint8_t out[BmpHeaderSize], int width, int height) {
    std::memset(out, 0, BmpHeaderSize);
    const uint32_t rowStride = uint32_t((width * 3 + 3) & ~3);
    const uint32_t imgBytes = rowStride * uint32_t(height);
    const uint32_t fileBytes = uint32_t(BmpHeaderSize) + imgBytes;
    const int32_t negHeight = -height; // Top-down DIB so row 0 streams first!
    auto put16 = [&](size_t off, uint16_t v) {
        out[off] = uint8_t(v & 0xFFu);
        out[off + 1] = uint8_t((v >> 8) & 0xFFu);
    };
    auto put32 = [&](size_t off, uint32_t v) {
        out[off] = uint8_t(v & 0xFFu);
        out[off + 1] = uint8_t((v >> 8) & 0xFFu);
        out[off + 2] = uint8_t((v >> 16) & 0xFFu);
        out[off + 3] = uint8_t((v >> 24) & 0xFFu);
    };
    out[0] = 'B';
    out[1] = 'M';
    put32(2, fileBytes);
    put32(10, uint32_t(BmpHeaderSize));
    put32(14, 40u); // BITMAPINFOHEADER
    put32(18, uint32_t(width));
    put32(22, static_cast<uint32_t>(negHeight));
    put16(26, 1u);  // planes
    put16(28, 24u); // 24-bit BGR
    put32(34, imgBytes);
}

inline void encodeRgb565RowToBgr24(const uint16_t *srcRow, uint8_t *dstBgr, int width) {
    for (int x = 0; x < width; ++x) {
        const uint16_t c = srcRow[x];
        const uint8_t r = uint8_t((((c >> 11) & 31u) * 255u) / 31u);
        const uint8_t g = uint8_t((((c >> 5) & 63u) * 255u) / 63u);
        const uint8_t b = uint8_t(((c & 31u) * 255u) / 31u);
        dstBgr[x * 3 + 0] = b;
        dstBgr[x * 3 + 1] = g;
        dstBgr[x * 3 + 2] = r;
    }
}

// Decodes hex-encoded payload (1-bit glyph bitmap or backup record bytes) into `outBits`.
inline size_t decodeHexBitmap(const char *hex, uint8_t *outBits, size_t maxBytes) {
    if (!hex || !outBits) return 0;
    auto nib = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
        if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
        return -1;
    };
    size_t count = 0;
    while (count < maxBytes && hex[0] && hex[1]) {
        const int hi = nib(hex[0]), lo = nib(hex[1]);
        if (hi < 0 || lo < 0) break;
        outBits[count++] = uint8_t((hi << 4) | lo);
        hex += 2;
    }
    return count;
}

inline void encodeBytesToHex(const uint8_t *bytes, size_t len, char *out) {
    static constexpr char kHex[] = "0123456789abcdef";
    for (size_t i = 0; i < len; ++i) {
        out[i * 2] = kHex[(bytes[i] >> 4) & 0xFu];
        out[i * 2 + 1] = kHex[bytes[i] & 0xFu];
    }
    out[len * 2] = '\0';
}

// Pure C++ host-testable Full Aquarium Save Backup & Restore JSON Codec (~360 bytes, zero heap alloc!).
inline size_t encodeBackupJson(const Scene &scene, char *out, size_t outCap) {
    if (!out || outCap < 400) return 0;
    ProgressRecord prog{}; encodeProgress(scene, prog);
    CollectionRecord col{}; encodeCollection(scene, col);
    WonderRecord won{}; encodeWonders(scene, won);
    StatsRecord stat{}; encodeStats(scene, stat);
    LayoutRecord lay{}; encodeLayout(scene, lay);
    EcoRecord eco{}; encodeEco(scene, eco);
    FocusWeekRecord fw{}; encodeFocusWeek(scene, fw);
    char hProg[sizeof(prog) * 2 + 1], hCol[sizeof(col) * 2 + 1], hWon[sizeof(won) * 2 + 1];
    char hStat[sizeof(stat) * 2 + 1], hLay[sizeof(lay) * 2 + 1], hEco[sizeof(eco) * 2 + 1];
    char hFw[sizeof(fw) * 2 + 1], hHats[TotalSpeciesCount * 2 + 1];
    encodeBytesToHex(prog, sizeof(prog), hProg);
    encodeBytesToHex(col, sizeof(col), hCol);
    encodeBytesToHex(won, sizeof(won), hWon);
    encodeBytesToHex(stat, sizeof(stat), hStat);
    encodeBytesToHex(lay, sizeof(lay), hLay);
    encodeBytesToHex(eco, sizeof(eco), hEco);
    encodeBytesToHex(fw, sizeof(fw), hFw);
    encodeBytesToHex(scene.allSpeciesHats(), TotalSpeciesCount, hHats);
    const int n = std::snprintf(
        out, outCap,
        "{\"v\":4,\"prog\":\"%s\",\"col\":\"%s\",\"won\":\"%s\",\"stat\":\"%s\","
        "\"lay\":\"%s\",\"eco\":\"%s\",\"fw\":\"%s\",\"hats\":\"%s\",\"pin\":%lu,\"chest\":%d,\"theme\":%u,"
        "\"amb\":%u,\"dgd\":%lu,\"dgm\":%u,\"bdg\":%u,\"wish\":%u,\"fm\":%lu,"
        "\"airx\":%d,\"airm\":%u,\"alon\":%u,\"alm\":%d,\"adim\":%u,\"csty\":%u,\"nlt\":%u,"
        "\"pm\":%u,\"cm\":%u,\"ar\":%u}",
        hProg, hCol, hWon, hStat, hLay, hEco, hFw, hHats,
        static_cast<unsigned long>(scene.pinnedMask()),
        int(scene.chestPositionX() + 0.5f),
        unsigned(scene.theme()),
        unsigned(scene.ambientMode()),
        static_cast<unsigned long>(scene.dailyGoalDate()),
        unsigned(scene.dailyGoalMask()),
        unsigned(scene.milestoneBadgesMask()),
        unsigned(scene.starWishCount()),
        static_cast<unsigned long>(scene.totalFocusMinutes),
        int(scene.airStonePositionX() + 0.5f),
        unsigned(scene.airStoneLevel()),
        scene.isAlarmEnabled() ? 1u : 0u,
        scene.alarmMinutesOfDay(),
        scene.isAutoDimEnabled() ? 1u : 0u,
        unsigned(scene.bigClockStyle()),
        unsigned(scene.nightlightColorTone()),
        unsigned(scene.propMask()),
        unsigned(scene.equippedCharms()),
        scene.dailySceneryRotateEnabled() ? 1u : 0u);
    return (n > 0 && size_t(n) < outCap) ? size_t(n) : 0;
}

inline bool restoreBackupJson(Scene &scene, const char *json) {
    if (!json) return false;
    auto findHex = [&](const char *key, uint8_t *dst, size_t exactLen) -> bool {
        const char *p = std::strstr(json, key);
        if (!p) return false;
        p += std::strlen(key);
        while (*p == ' ' || *p == ':' || *p == '"') ++p;
        return decodeHexBitmap(p, dst, exactLen) == exactLen;
    };
    auto findUlong = [&](const char *key, unsigned long &val) -> bool {
        const char *p = std::strstr(json, key);
        if (!p) return false;
        p += std::strlen(key);
        while (*p == ' ' || *p == ':') ++p;
        if (*p < '0' || *p > '9') return false;
        val = std::strtoul(p, nullptr, 10);
        return true;
    };
    unsigned long ver = 0;
    if (!findUlong("\"v\"", ver) || ver != 4) return false;
    ProgressRecord prog{};
    CollectionRecord col{};
    WonderRecord won{};
    StatsRecord stat{};
    LayoutRecord lay{};
    uint8_t hats[TotalSpeciesCount]{};
    if (!findHex("\"prog\"", prog, sizeof(prog))) return false;
    if (!findHex("\"col\"", col, sizeof(col))) return false;
    if (!findHex("\"won\"", won, sizeof(won))) return false;
    if (!findHex("\"stat\"", stat, sizeof(stat))) return false;
    if (!findHex("\"lay\"", lay, sizeof(lay))) return false;
    if (!findHex("\"hats\"", hats, sizeof(hats))) return false;
    // Validate & apply core records (collection first so fish species exist before progress/layout)
    if (!restoreCollection(scene, col)) return false;
    if (!restoreProgress(scene, prog)) return false;
    if (!restoreWonders(scene, won)) return false;
    if (!restoreStats(scene, stat)) return false;
    if (!restoreLayout(scene, lay)) return false;
    scene.restoreSpeciesHats(hats, TotalSpeciesCount);
    unsigned long v = 0;
    if (findUlong("\"pin\"", v)) scene.setPinnedMask(uint32_t(v));
    if (findUlong("\"chest\"", v) && v >= 24 && v <= unsigned(W - 24)) scene.setChestPositionX(float(v));
    if (findUlong("\"theme\"", v) && v < TankThemeCount) scene.setTheme(static_cast<TankTheme>(v));
    if (findUlong("\"amb\"", v) && v <= 5) scene.setAmbientMode(static_cast<AmbientMode>(v));
    EcoRecord eco{};
    if (findHex("\"eco\"", eco, sizeof(eco))) restoreEco(scene, eco);
    FocusWeekRecord fw{};
    if (findHex("\"fw\"", fw, sizeof(fw))) restoreFocusWeek(scene, fw);
    unsigned long dgd = 0, dgm = 0;
    if (findUlong("\"dgd\"", dgd) && findUlong("\"dgm\"", dgm)) scene.restoreDailyGoals(uint32_t(dgd), uint8_t(dgm));
    unsigned long bdg = 0, wish = 0;
    if (findUlong("\"bdg\"", bdg)) {
        findUlong("\"wish\"", wish);
        scene.restoreMilestoneBadges(uint8_t(bdg), uint16_t(wish));
    }
    if (findUlong("\"fm\"", v)) scene.totalFocusMinutes = uint32_t(v);
    if (findUlong("\"airx\"", v) && v >= 26 && v <= unsigned(W - 26)) scene.setAirStonePositionX(float(v));
    if (findUlong("\"airm\"", v) && v <= 2) scene.setAirStoneMode(uint8_t(v));
    unsigned long alon = 0, alm = 450;
    if (findUlong("\"alon\"", alon)) {
        findUlong("\"alm\"", alm);
        scene.setAlarm(alon != 0, uint8_t((alm / 60) % 24), uint8_t(alm % 60));
    }
    if (findUlong("\"adim\"", v)) scene.setAutoDim(v != 0);
    if (findUlong("\"csty\"", v) && v < 4) scene.setBigClockStyle(static_cast<BigClockStyle>(v));
    if (findUlong("\"nlt\"", v) && v < 3) scene.setNightlightColorTone(uint8_t(v));
    if (findUlong("\"pm\"", v) && v <= 0xFFu) scene.setPropMask(uint8_t(v), false);
    if (findUlong("\"cm\"", v) && v <= 0x0Fu) scene.setEquippedCharmsMask(uint8_t(v), false);
    if (findUlong("\"ar\"", v)) scene.setDailySceneryRotate(v != 0, false);
    scene.collectionDirty = scene.wonderDirty = scene.statsDirty = scene.layoutDirty = true;
    scene.pinnedDirty = scene.dailyGoalsDirty = scene.hatsDirty = scene.badgesDirty = true;
    scene.focusWeekDirty = scene.nightlightToneDirty = scene.sceneryDirty = true;
    return true;
}

#ifdef ARDUINO
#include <WiFi.h>
#include <WebServer.h>

// Phone Wireless Studio 3.0 (100% offline-capable in SoftAP or LAN, 0 Wi-Fi power when closed!).
static const char kPhoneStudioHtml[] PROGMEM = R"HTML(<!doctype html>
<html lang="zh"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>口袋蜡笔鱼缸 · 手机小屋 6.5</title>
<style>
body{margin:0;padding:14px;font-family:-apple-system,BlinkMacSystemFont,"PingFang SC","Microsoft YaHei",sans-serif;background:#eef8f8;color:#272f4e}
.card{max-width:420px;margin:0 auto 12px;background:#fffaf0;border:2px solid #272f4e;border-radius:16px;padding:13px;box-shadow:0 3px 0 #c6e2e4}
h1{font-size:18px;margin:0 0 4px}h2{font-size:15px;margin:0 0 7px;color:#2c7080}
p{font-size:12.5px;margin:3px 0 8px;color:#4a6170;line-height:1.45}
img{width:100%;border-radius:10px;border:2px solid #272f4e;image-rendering:pixelated;background:#bfe8ee;display:block}
.btn{display:block;width:100%;box-sizing:border-box;text-align:center;padding:10px;margin-top:8px;border-radius:11px;border:2px solid #272f4e;font-weight:700;font-size:13.5px;text-decoration:none;color:#272f4e;background:#a8ecd4;cursor:pointer}
.btn.peach{background:#ffd8c2}.btn.sky{background:#bceaf4}.btn.gold{background:#ffea9e}.btn.sub{background:#e4f2f4;font-size:12.5px;padding:8px}
.grid{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;margin-top:6px}
.grid2{display:grid;grid-template-columns:repeat(2,1fr);gap:6px;margin-top:6px}
.chip{padding:7px 4px;border-radius:10px;border:2px solid #272f4e;background:#fff;font-weight:700;font-size:12px;color:#272f4e;cursor:pointer;text-align:center}
.chip.mint{background:#c2f2df}.chip.peach{background:#ffdec8}.chip.sky{background:#c6eef8}.chip.gold{background:#fff0b4}.chip.off{background:#eef4f5;color:#7d94a0;border-color:#98b0bc}
.pills{display:flex;flex-wrap:wrap;gap:5px;margin-top:6px}
.pill{padding:3px 7px;border-radius:99px;border:1.5px solid #272f4e;background:#eaf8fa;font-size:11px;font-weight:700;color:#272f4e}
.pill.star{background:#fff1be}
.thumbs{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;margin-top:8px}
.thumb{border:2px solid #272f4e;border-radius:8px;overflow:hidden;cursor:pointer;background:#d2eef2;text-align:center;font-size:11px;padding-bottom:2px}
.thumb.sel{border-color:#e8745a;box-shadow:0 0 0 2px #ffcab8}
.thumb img{border:0;border-radius:0;margin-bottom:2px}
input[type=text],input[type=time],select{width:100%;box-sizing:border-box;padding:9px;margin-top:6px;border-radius:10px;border:2px solid #272f4e;font-size:14px;background:#fff;color:#272f4e}
.msg{margin-top:6px;font-size:12.5px;font-weight:700;color:#267a5c;min-height:16px}
label.chk{display:flex;align-items:center;gap:6px;font-size:12.5px;margin-top:6px;color:#2c7080;font-weight:700}
</style></head><body>
<div class="card">
<h1>🐟 口袋蜡笔鱼缸 · 手机小屋 6.5</h1>
<p>拍立得相册：<b id="gc">0</b>/12 张 · 漂流信：<b id="nc">0</b>/4 · 昵称：<b id="nmc">0</b>/8 · 存储：<b id="fs">-</b></p>
<div class="pills" id="live"></div>
<div class="pills" id="roster"></div>
<div class="msg" id="hmsg"></div>
</div>
<div class="card">
<h2>📸 拍立得成长相册墙（最多存 12 张）</h2>
<img id="pic" src="/photo.bmp" alt="Aquarium Polaroid">
<div class="grid2" style="margin-top:8px">
<a id="dlpic" class="btn" style="margin-top:0" href="/photo.bmp" download="aquarium_polaroid.bmp">保存原图 (.bmp)</a>
<button class="btn peach" style="margin-top:0" onclick="makeJournalCard()">✨ 生成手账纪念卡</button>
</div>
<button class="btn sky" onclick="selLive()">📷 刷新实时鱼缸画面（含最新头饰/布景）</button>
<canvas id="jcv" width="680" height="820" style="display:none"></canvas>
<div class="thumbs" id="gal"></div>
<div class="msg" id="jmsg"></div>
</div>
<div class="card">
<h2>🎛️ 远程亮度 / 音量 / 声景微调</h2>
<p>亮度：<b id="blv">50%</b><input id="bsl" type="range" min="6" max="100" value="50" style="width:100%" oninput="document.getElementById('blv').textContent=this.value+'%'" onchange="sendCtrl({bright:this.value})"></p>
<p style="margin-top:6px">音量：<b id="vlv">50%</b><input id="vsl" type="range" min="0" max="100" value="50" style="width:100%" oninput="document.getElementById('vlv').textContent=this.value+'%'" onchange="sendCtrl({vol:this.value})"></p>
<div class="grid2" style="margin-top:8px">
<button class="chip peach" id="mbtn" onclick="toggleMute()">🔊 有声</button>
<select id="ambsel" style="margin-top:0;padding:6px" onchange="sendCtrl({amb:this.value})">
<option value="0">🔇 声景：关闭</option><option value="1">🌊 深海暖流</option><option value="2">🌧 绵绵雨夜</option>
<option value="3">🎵 水底八音盒</option><option value="4">🔮 水晶冥想钵</option><option value="5">📻 留声机</option>
</select>
</div>
<div class="msg" id="cmsg"></div>
</div>
<div class="card">
<h2>🪸 鱼缸布景开关（伙伴 / 造景 / 挂件）</h2>
<p>石窝与两丛前景水草常驻护航生态；下方 12 项一键请出或收起，点完可刷图即时预览：</p>
<div class="grid2" id="scn_props"></div>
<div class="grid2" id="scn_charms" style="margin-top:6px"></div>
<div class="grid2" style="margin-top:8px">
<button class="chip gold" onclick="scnAct('rand',0)">🎲 清爽随机搭配</button>
<button class="chip sky" id="scn_auto" onclick="scnAct('auto',0)">📅 每日随机:开</button>
<button class="chip mint" onclick="scnAct('all',0)">✨ 全部请出/极简</button>
<button class="chip peach" onclick="selLive();window.scrollTo({top:180,behavior:'smooth'})">📷 刷图看效果</button>
</div>
<div class="msg" id="smsg"></div>
</div>
<div class="card">
<h2>🎬 手机一键遥控展示台</h2>
<p>拍视频/给朋友展示鱼缸超顺手！点击立即下发指令：</p>
<label class="chk"><input id="autoex" type="checkbox" checked> 点按奇遇/特效后自动退屏播放</label>
<div class="grid">
<button class="chip sky" onclick="rem('wonder',0)">🐳 蓝鲸</button>
<button class="chip sky" onclick="rem('wonder',1)">🪁 蝠鲼</button>
<button class="chip gold" onclick="rem('wonder',2)">🚤 潜艇</button>
<button class="chip peach" onclick="rem('wonder',3)">🧜 美人鱼</button>
<button class="chip sky" onclick="rem('wonder',4)">🌙 月水母</button>
<button class="chip peach" onclick="rem('wonder',5)">🍾 漂流瓶</button>
<button class="chip mint" onclick="rem('wonder',6)">🌈 阵雨虹</button>
<button class="chip sky" onclick="rem('wonder',7)">✨ 蓝眼泪</button>
<button class="chip gold" onclick="rem('wonder',8)">🏮 灯笼鱼</button>
</div>
<div class="grid2">
<button class="chip peach" onclick="rem('fairy',0)">🌟 撒彩虹仙女饵</button>
<button class="chip mint" onclick="rem('airstone',0)">🫧 切换氧气石</button>
<button class="chip gold" onclick="rem('snap',0)">📷 唤鱼拍合影</button>
<button class="chip sky" onclick="rem('alarmtest',0)">🌅 试听日出闹钟</button>
<button class="chip peach" onclick="rem('boat',0)">⛵ 放折纸小船</button>
<button class="chip mint" onclick="rem('snail',0)">🐌 召小螺上壁</button>
<button class="chip sky" onclick="rem('snailfront',0)">🔍 小螺爬前玻璃</button>
<button class="chip gold" onclick="rem('randscenery',0)">🎲 随机搭配布景</button>
<button class="chip peach" onclick="rem('bloom',0)">🌸 体验水草开花</button>
<button class="chip gold" onclick="rem('eggs',0)">🥚 体验产卵孵化</button>
<button class="chip sky" onclick="rem('nightlight',0)">🌙 切换微光夜灯</button>
<button class="chip peach" onclick="rem('nltone',0)">🎨 切换夜灯光色</button>
<button class="chip peach" onclick="rem('lotus',0)">🪷 绽放水面睡莲</button>
<button class="chip mint" onclick="rem('resetlayout',0)">🪨 恢复清爽默认造景</button>
</div>
<div class="grid2">
<button class="chip" onclick="rem('theme',0)">☀ 阳光浅海</button>
<button class="chip peach" onclick="rem('theme',1)">🌸 樱花春海</button>
<button class="chip sky" onclick="rem('theme',2)">🌌 极光深海</button>
<button class="chip gold" onclick="rem('theme',3)">☕ 琥珀夕海</button>
</div>
<div class="msg" id="rmsg"></div>
</div>
<div class="card">
<h2>🎵 鱼缸留声机 3 槽自定义歌单 &amp; 音效台</h2>
<p>把喜欢的歌 (.mp3/.wav/.m4a) 转成水底无损压缩音轨存入板载 9.9MB 存储（最多 3 首轮播），或一键试听内置乐曲：</p>
<div class="grid">
<button class="chip gold" onclick="rem('juke',0)">🎸 浅海尤克</button>
<button class="chip sky" onclick="rem('juke',1)">🎹 雨夜电钢</button>
<button class="chip mint" onclick="rem('juke',2)">🪘 珊瑚马林</button>
<button class="chip peach" id="cb0" onclick="rem('juke',3)">💿 自定义曲1</button>
<button class="chip peach" id="cb1" onclick="rem('juke',4)">💿 自定义曲2</button>
<button class="chip peach" id="cb2" onclick="rem('juke',5)">💿 自定义曲3</button>
<button class="chip sky" onclick="rem('sfx',0)">🐳 鲸歌合唱</button>
<button class="chip peach" onclick="rem('sfx',1)">🌊 海鸥浪花</button>
<button class="chip gold" onclick="rem('sfx',2)">🎺 欢庆小号</button>
</div>
<select id="auslot" style="margin-top:8px">
<option value="bgm">自定义歌单 · 曲目 1（最长 42 秒循环）</option>
<option value="bgm2">自定义歌单 · 曲目 2（最长 42 秒循环）</option>
<option value="bgm3">自定义歌单 · 曲目 3（最长 42 秒循环）</option>
<option value="alarm">自定义日出闹钟铃声（最长 42 秒）</option>
<option value="greet">迎主 / 彩蛋趣味短语音（最长 5 秒）</option>
</select>
<input id="aufile" type="file" accept="audio/*" style="margin-top:6px;font-size:12px">
<button class="btn peach" onclick="uploadAudio()">转码并写入鱼缸存储</button>
<div class="pills" id="audel" style="margin-top:8px"></div>
<button class="btn sub" onclick="clearAudio()">恢复当前下拉槽位默认音轨</button>
<div class="msg" id="amsg"></div>
</div>
<div class="card">
<h2>🕒 手机一键校时 &amp; 自定义日出闹钟</h2>
<button class="btn sky" onclick="syncTime()">立即用手机时间校准鱼缸</button>
<div class="grid2" style="margin-top:8px">
<input id="altm" type="time" value="07:30">
<select id="alon"><option value="1">闹钟开启</option><option value="0">闹钟关闭</option></select>
</div>
<button class="btn gold" onclick="saveAlarm()">保存日出唤醒闹钟</button>
<div class="msg" id="tmsg"></div>
</div>
<div class="card">
<h2>🏷️ 给爱鱼起专属中文昵称</h2>
<select id="sp">
<option value="0">#1 金鱼</option><option value="1">#2 蓝倒吊</option><option value="2">#3 蓝红斗鱼</option>
<option value="3">#4 小丑鱼</option><option value="4">#5 珍珠马甲</option><option value="5">#6 孔雀鱼</option>
<option value="6">#7 刚果斑点鲀</option><option value="7">#8 霓虹灯鱼</option><option value="8">#9 皇家神仙鱼</option>
<option value="9">#10 七彩神仙鱼</option><option value="10">#11 黄金小海马</option><option value="11">#12 斑马狮子鱼</option>
<option value="12">#13 金斑河豚</option><option value="13">#14 珊瑚河豚</option><option value="14">#15 星光小水母</option>
<option value="15">#16 樱花美西螈</option><option value="16">#17 珊瑚小章鱼</option><option value="17">#18 小绿海龟</option>
<option value="18">#19 黄色小木瓜</option><option value="19">#20 红白丹顶鲤</option><option value="20">#21 微笑小白鲸</option>
<option value="21">#22 冰海叶海龙</option>
</select>
<input id="nick" type="text" maxlength="12" placeholder="例如：胖橘 / 泡芙 / 多莉">
<canvas id="cvn" width="88" height="14" style="display:none"></canvas>
<button class="btn gold" onclick="sendNick()">保存爱鱼昵称</button>
<button class="btn sub" onclick="clearNicks()">清空全部昵称</button>
<div class="msg" id="nmsg"></div>
</div>
<div class="card">
<h2>🍾 往漂流瓶写悄悄话</h2>
<input id="txt" type="text" maxlength="24" placeholder="例如：今天也要开心哦~">
<canvas id="cv" width="160" height="18" style="display:none"></canvas>
<button class="btn peach" onclick="sendNote()">塞进漂流瓶</button>
<button class="btn sub" onclick="clearNotes()">清空全部悄悄话</button>
<div class="msg" id="msg"></div>
</div>
<div class="card">
<h2>💾 完整存档备份与恢复</h2>
<a class="btn" href="/backup.json" download="aquarium_backup.json">导出备份文件 (.json)</a>
<input id="bkfile" type="file" accept=".json,application/json" style="margin-top:8px;font-size:12px">
<button class="btn sub" onclick="restoreBk()">上传并恢复备份</button>
<div class="msg" id="bmsg"></div>
</div>
<script>
let curSlot=-1,lastSt=null;
const HATS=['👑皇冠','🎀蝴蝶结','🏴‍☠️海盗帽','🌱小绿芽','🚫无饰品','🎅圣诞帽'];
const PROPS=['🦀小螃蟹','🐚小寄居蟹','🐌黄金小螺','🪱花园鳗','🦪珍珠贝壳','🪸珊瑚海葵','📦沉船宝箱','🫧氧气石'];
const CHARMS=['⭐幸运海星','🐚粉嫩扇贝','🍀四叶海草','🍾小漂流瓶'];
function renderScenery(pm,cm,cu,ar){
  const pe=document.getElementById('scn_props'),ce=document.getElementById('scn_charms'),ae=document.getElementById('scn_auto');
  if(!pe||!ce)return;
  pe.innerHTML='';
  PROPS.forEach((n,i)=>{
    const on=!!(pm&(1<<i));
    const b=document.createElement('button');
    b.className='chip '+(on?(i<4?'peach':'mint'):'off');
    b.textContent=n+(on?' ✓':' · 收起');
    b.onclick=()=>scnAct('prop',i);
    pe.appendChild(b);
  });
  ce.innerHTML='';
  CHARMS.forEach((n,i)=>{
    const unl=!!(cu&(1<<i)),on=unl&&!!(cm&(1<<i));
    const b=document.createElement('button');
    b.className='chip '+(on?'gold':'off');
    b.textContent=unl?(n+(on?' ✓':' · 未摆')):(n+' 🔒');
    if(!unl)b.disabled=true; else b.onclick=()=>scnAct('charm',i);
    ce.appendChild(b);
  });
  if(ae){ae.textContent=ar?'📅 每日随机:开':'📅 每日随机:关';ae.className='chip '+(ar?'sky':'off');}
}
async function scnAct(act,id){
  const m=document.getElementById('smsg');
  try{
    const r=await fetch('/scenery',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:`act=${act}&id=${id}`});
    if(r.ok){const j=await r.json();renderScenery(j.pm,j.cm,j.cu,j.ar);m.textContent='✨ 布景已实时更新并保存！点「刷图看效果」可预览~';}
    else m.textContent='更新失败';
  }catch(e){m.textContent='连接已断开';}
}
function selPhoto(s){
  curSlot=s;
  const u=s<0?'/photo.bmp':'/photo.bmp?slot='+s;
  document.getElementById('pic').src=u+(u.includes('?')?'&t=':'?t=')+Date.now();
  const dl=document.getElementById('dlpic');dl.href=u;dl.download='aquarium_snap_'+(s<0?'live':(s+1))+'.bmp';
  document.querySelectorAll('.thumb').forEach(el=>el.classList.toggle('sel',Number(el.dataset.s)===s));
}
function selLive(){
  curSlot=-2;
  const u='/photo.bmp?live=1&t='+Date.now();
  document.getElementById('pic').src=u;
  const dl=document.getElementById('dlpic');dl.href=u;dl.download='aquarium_live.bmp';
  document.querySelectorAll('.thumb').forEach(el=>el.classList.remove('sel'));
  document.getElementById('jmsg').textContent='📸 已抓取当前实时鱼缸画面，可直接保存或生成手账卡！';
}
async function setHat(sp,st){
  const m=document.getElementById('hmsg');
  try{
    const r=await fetch('/hat',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:`sp=${sp}&style=${st}`});
    m.textContent=r.ok?`✨ 已为 ${SP[sp]||('#'+sp)} 换上 ${HATS[st]||''}！`:'换装失败';
  }catch(e){m.textContent='连接已断开';}
}
function makeJournalCard(){
  const img=document.getElementById('pic'),cv=document.getElementById('jcv'),m=document.getElementById('jmsg');
  if(!img.complete||!img.naturalWidth){m.textContent='请等待上方照片加载完成哦~';return;}
  const ctx=cv.getContext('2d');
  ctx.fillStyle='#fffaf0';ctx.fillRect(0,0,680,820);
  ctx.strokeStyle='#272f4e';ctx.lineWidth=8;ctx.strokeRect(16,16,648,788);
  ctx.fillStyle='#272f4e';ctx.font='bold 28px "PingFang SC","Microsoft YaHei",sans-serif';
  ctx.textAlign='center';ctx.fillText('🐠 口袋蜡笔水族箱 · 今日手账',340,68);
  ctx.fillStyle='#eaf7f8';ctx.fillRect(38,94,604,458);
  ctx.imageSmoothingEnabled=false;ctx.drawImage(img,42,98,596,450);
  ctx.strokeStyle='#272f4e';ctx.lineWidth=4;ctx.strokeRect(42,98,596,450);
  const st=lastSt||{},d=new Date();
  const dt=`${d.getFullYear()}.${String(d.getMonth()+1).padStart(2,'0')}.${String(d.getDate()).padStart(2,'0')}`;
  const fav=(st.favSp!==undefined&&SP[st.favSp])?SP[st.favSp]:'小金鱼';
  const wx=(st.temp!==undefined&&st.temp>-90)?(`🌡️ ${st.temp}°C`+(st.tMin>-90&&st.tMax>-90?` (${st.tMin}~${st.tMax}°C)`:'')):'☀️ 晴朗好心情';
  ctx.fillStyle='#272f4e';ctx.font='bold 24px sans-serif';ctx.textAlign='left';
  ctx.fillText(`📅 ${dt}   ·   陪伴第 ${st.days||1} 天`,46,602);
  ctx.fillStyle='#3d7080';ctx.font='21px sans-serif';
  ctx.fillText(`👑 头号爱鱼：${fav}     🍤 累计投喂：${st.meals||0} 次`,46,646);
  ctx.fillText(`${wx}     🎯 本周专注：${st.weekFocus||0} 分钟`,46,686);
  ctx.fillStyle='#f8e8d0';ctx.fillRect(44,714,592,62);
  ctx.fillStyle='#784830';ctx.font='bold 20px sans-serif';ctx.textAlign='center';
  ctx.fillText('✨ “慢慢呼吸，听听水声，小鱼今天也在等你呀~”',340,753);
  const a=document.createElement('a');a.href=cv.toDataURL('image/png');
  a.download='aquarium_journal_'+dt.replaceAll('.','')+'.png';a.click();
  m.textContent='✨ 今日鱼缸手账纪念卡已生成并开始下载！';
}
const SP=['金鱼','蓝倒吊','斗鱼','小丑鱼','珍珠马甲','孔雀鱼','斑点鲀','霓虹灯','神仙鱼','七彩鱼','小海马','狮子鱼','金斑豚','珊瑚豚','星水母','美西螈','小章鱼','小海龟','小木瓜','丹顶鲤','小白鲸','叶海龙'];
async function refreshStatus(){
  try{
    const r=await fetch('/status');const j=await r.json();lastSt=j;
    const bm=j.bgmMask||0;
    for(let k=0;k<3;k++){const b=document.getElementById('cb'+k);if(b)b.textContent=(bm&(1<<k))?`💿 自定义曲${k+1} ✓`:`💿 自定义曲${k+1} (空)`;}
    const ad=document.getElementById('audel');
    if(ad){
      ad.innerHTML='';
      const addDel=(sl,lb)=>{const b=document.createElement('button');b.className='pill';b.style.cursor='pointer';b.textContent='✕ 删除'+lb;b.onclick=()=>delAu(sl,lb);ad.appendChild(b);};
      if(bm&1)addDel('bgm','自定义曲1');
      if(bm&2)addDel('bgm2','自定义曲2');
      if(bm&4)addDel('bgm3','自定义曲3');
      if(j.hasAlarm)addDel('alarm','自定义闹钟');
      if(j.hasGreet)addDel('greet','迎主语音');
    }
    if(j.bright!==undefined){document.getElementById('bsl').value=j.bright;document.getElementById('blv').textContent=j.bright+'%';}
    if(j.vol!==undefined){document.getElementById('vsl').value=j.vol;document.getElementById('vlv').textContent=j.vol+'%';}
    if(j.muted!==undefined){const mb=document.getElementById('mbtn');mb.dataset.m=j.muted?1:0;mb.textContent=j.muted?'🔇 已静音 (点此恢复)':'🔊 有声 (点此静音)';}
    if(j.amb!==undefined)document.getElementById('ambsel').value=String(j.amb);
    if(j.pm!==undefined)renderScenery(j.pm,j.cm||0,j.cu||0,j.ar?1:0);
    document.getElementById('nc').textContent=j.notes;
    document.getElementById('nmc').textContent=j.names;
    document.getElementById('gc').textContent=j.gallery||0;
    if(j.fsTot>0)document.getElementById('fs').textContent=(j.fsUsed/1024).toFixed(1)+'/'+(j.fsTot/1024).toFixed(1)+'MB';
    const lv=document.getElementById('live');lv.innerHTML='';
    const addP=(t,cls='')=>{const s=document.createElement('span');s.className='pill '+cls;s.textContent=t;lv.appendChild(s);};
    if(j.usb!==undefined)addP(j.usb?(j.batPct>=0&&j.batPct<100?`⚡ 充电中 ${j.batPct}%`:`⚡ USB供电 ${j.batPct>=0?j.batPct+'%':''}`):`🔋 电池 ${j.batPct}% (${(j.vbat||0).toFixed(2)}V)${j.eco?' 省电':''}`);
    if(j.fw)addP(`💎 ${j.fw}${j.cpu?' · '+j.cpu+'MHz':''}`);
    if(j.temp!==undefined&&j.temp>-90)addP(`🌡️ ${j.temp}°C`);
    if(j.fps!==undefined)addP(`✨ ${Number(j.fps).toFixed(1)} FPS`);
    if(j.days!==undefined)addP(`📅 陪伴 ${j.days} 天 · 投喂 ${j.meals||0} 次`);
    if(j.hatched!==undefined||j.blooms!==undefined)addP(`🌱 孵育 ${j.hatched||0} 苗 · 开花 ${j.blooms||0} 朵`);
    const ro=document.getElementById('roster');ro.innerHTML='';
    if(Array.isArray(j.roster)){
      j.roster.forEach(f=>{
        const s=document.createElement('span');s.className='pill'+(f.st>=3?' star':'');
        s.textContent=`${f.pin?'📌':''}${SP[f.sp]||('#'+f.sp)} ${'★'.repeat(f.st)}${'☆'.repeat(3-f.st)} (${f.aff})`;
        if(f.st>=3){
          const sel=document.createElement('select');
          sel.style.cssText='width:auto;margin:0 0 0 4px;padding:1px 4px;font-size:11px;border-radius:8px;border:1px solid #272f4e;background:#fffaf0';
          HATS.forEach((h,hi)=>{const o=document.createElement('option');o.value=hi;o.textContent=h;if(Number(f.hat||0)===hi)o.selected=true;sel.appendChild(o);});
          sel.onchange=()=>setHat(f.sp,sel.value);
          s.appendChild(sel);
        }
        ro.appendChild(s);
      });
    }
    if(j.alarm){document.getElementById('altm').value=j.alarm;document.getElementById('alon').value=j.alarmOn?'1':'0';}
    const g=document.getElementById('gal');g.innerHTML='';
    const cnt=j.gallery||0;
    for(let i=0;i<cnt;i++){
      const d=document.createElement('div');d.className='thumb'+(i===0?' sel':'');d.dataset.s=i;
      d.innerHTML=`<img src="/photo.bmp?slot=${i}" loading="lazy">#${i+1}`;
      d.onclick=()=>selPhoto(i);g.appendChild(d);
    }
    if(cnt>0&&curSlot<0)selPhoto(0);
  }catch(e){}
}
refreshStatus();
function rasterHex(cv,text,w,h,fs){
  const ctx=cv.getContext('2d');ctx.fillStyle='#fff';ctx.fillRect(0,0,w,h);
  ctx.fillStyle='#000';ctx.font='bold '+fs+'px "PingFang SC","Microsoft YaHei",sans-serif';
  ctx.textAlign='center';ctx.textBaseline='middle';ctx.fillText(text,w/2,h/2+0.5,w-4);
  const d=ctx.getImageData(0,0,w,h).data,stride=w/8;let hex='';
  for(let y=0;y<h;y++){for(let bx=0;bx<stride;bx++){let b=0;for(let k=0;k<8;k++){const i=(y*w+bx*8+k)*4;if(d[i]*0.3+d[i+1]*0.59+d[i+2]*0.11<155)b|=(1<<(7-k));}hex+=(b<16?'0':'')+b.toString(16);}}
  return hex;
}
async function rem(cmd,id){
  const m=document.getElementById('rmsg'),ex=document.getElementById('autoex').checked?1:0;
  try{const r=await fetch('/remote',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:`cmd=${cmd}&id=${id}&exit=${ex}`});m.textContent=r.ok?(ex?'✨ 已下发！鱼缸正在退屏播放...':'✨ 已加入指令队列，退出小屋即可看到'):'指令失败';}catch(e){m.textContent='连接已断开';}
}
async function syncTime(){
  const d=new Date(),m=document.getElementById('tmsg');
  const body=`y=${d.getFullYear()}&mo=${d.getMonth()+1}&d=${d.getDate()}&h=${d.getHours()}&mi=${d.getMinutes()}&s=${d.getSeconds()}`;
  try{const r=await fetch('/sync_time',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});m.textContent=r.ok?`✨ 已校准为 ${d.getFullYear()}-${d.getMonth()+1}-${d.getDate()} ${String(d.getHours()).padStart(2,'0')}:${String(d.getMinutes()).padStart(2,'0')}`:'校准失败';}catch(e){m.textContent='连接已断开';}
}
async function saveAlarm(){
  const m=document.getElementById('tmsg'),t=document.getElementById('altm').value||'07:30',on=document.getElementById('alon').value;
  const parts=t.split(':');const h=parseInt(parts[0]||7,10),mi=parseInt(parts[1]||30,10);
  try{const r=await fetch('/alarm',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:`on=${on}&h=${h}&m=${mi}`});m.textContent=r.ok?(on==='1'?`🌅 日出闹钟已设为 ${String(h).padStart(2,'0')}:${String(mi).padStart(2,'0')}`:'已关闭日出闹钟'):'设置失败';}catch(e){m.textContent='连接已断开';}
}
async function sendNick(){
  const t=document.getElementById('nick').value.trim(),sp=document.getElementById('sp').value,m=document.getElementById('nmsg');
  if(!t){m.textContent='请先输入昵称哦~';return;}
  const hex=rasterHex(document.getElementById('cvn'),t,88,14,11);
  const ascii=t.replace(/[^\x20-\x7e]/g,'').slice(0,14);
  const body=`sp=${sp}&w=88&h=14&bits=${hex}&ascii=${encodeURIComponent(ascii)}`;
  try{const r=await fetch('/nickname',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});m.textContent=r.ok?'🏷️ 昵称已保存！':'保存失败';document.getElementById('nick').value='';refreshStatus();}catch(e){m.textContent='连接已断开';}
}
async function clearNicks(){try{await fetch('/clear_nicks',{method:'POST'});document.getElementById('nmsg').textContent='已清空全部昵称';refreshStatus();}catch(e){}}
async function sendNote(){
  const t=document.getElementById('txt').value.trim(),m=document.getElementById('msg');
  if(!t){m.textContent='请先写一句悄悄话哦~';return;}
  const hex=rasterHex(document.getElementById('cv'),t,160,18,13);
  const ascii=t.replace(/[^\x20-\x7e]/g,'').slice(0,24);
  const body=`w=160&h=18&bits=${hex}&ascii=${encodeURIComponent(ascii)}`;
  try{const r=await fetch('/note',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});m.textContent=r.ok?'✨ 已塞进漂流瓶！退出小屋即可点开':'发送失败';document.getElementById('txt').value='';refreshStatus();}catch(e){m.textContent='连接已断开';}
}
async function clearNotes(){try{await fetch('/clear_notes',{method:'POST'});document.getElementById('msg').textContent='已清空全部悄悄话';refreshStatus();}catch(e){}}
async function restoreBk(){
  const inp=document.getElementById('bkfile'),m=document.getElementById('bmsg');
  if(!inp.files||!inp.files[0]){m.textContent='请先选择之前导出的 .json 备份文件';return;}
  const text=await inp.files[0].text();
  try{const r=await fetch('/restore',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'json='+encodeURIComponent(text)});m.textContent=r.ok?'🎉 备份恢复成功！退出小屋即可看到':'备份文件无效';}catch(e){m.textContent='连接已断开';}
}
const IMA_IDX=[-1,-1,-1,-1,2,4,6,8,-1,-1,-1,-1,2,4,6,8];
const IMA_STP=[7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767];
function encodeAdp1(f32,loop){
  const n=f32.length,dataLen=(n+1)>>1,out=new Uint8Array(16+dataLen),dv=new DataView(out.buffer);
  dv.setUint32(0,0x41445031,true);dv.setUint32(4,22050,true);dv.setUint32(8,n,true);dv.setUint16(12,(loop?1:0)|2,true);dv.setUint16(14,0,true);
  let peak=0.01;for(let i=0;i<n;i++){const a=Math.abs(f32[i]);if(a>peak)peak=a;}
  const gain=26500/peak,fade=Math.min(4400,n>>3);
  let pred=0,idx=0,lo=0;
  for(let i=0;i<n;i++){
    let env=1;if(i<fade)env=i/fade;else if(i>n-fade)env=(n-i)/fade;
    const s=Math.max(-32768,Math.min(32767,Math.round(f32[i]*gain*env)));
    let diff=s-pred,nib=0;if(diff<0){nib=8;diff=-diff;}
    const st=IMA_STP[idx];let vp=st>>3;
    if(diff>=st){nib|=4;diff-=st;vp+=st;}if(diff>=(st>>1)){nib|=2;diff-=(st>>1);vp+=(st>>1);}if(diff>=(st>>2)){nib|=1;vp+=(st>>2);}
    pred+=(nib&8)?-vp:vp;if(pred>32767)pred=32767;else if(pred<-32768)pred=-32768;
    idx=Math.max(0,Math.min(88,idx+IMA_IDX[nib]));
    if((i&1)===0){lo=nib;if(i+1===n)out[16+(i>>1)]=lo;}else out[16+(i>>1)]=lo|(nib<<4);
  }
  return out;
}
async function uploadAudio(){
  const inp=document.getElementById('aufile'),slot=document.getElementById('auslot').value,m=document.getElementById('amsg');
  if(!inp.files||!inp.files[0]){m.textContent='请先在手机里挑一首音频文件哦~';return;}
  m.textContent='⏳ 正在手机端无损重采样并压缩...';
  try{
    const arr=await inp.files[0].arrayBuffer();
    const AC=window.AudioContext||window.webkitAudioContext;
    const ctx=new AC();const decoded=await ctx.decodeAudioData(arr);ctx.close();
    const maxSec=(slot==='greet')?5:42;
    const dur=Math.min(decoded.duration,maxSec);
    const len=Math.max(11025,Math.floor(dur*22050));
    const off=new OfflineAudioContext(1,len,22050);
    const src=off.createBufferSource();src.buffer=decoded;src.connect(off.destination);src.start(0);
    const rendered=await off.startRendering();
    const adp=encodeAdp1(rendered.getChannelData(0),slot!=='greet');
    m.textContent=`⏳ 正在写入鱼缸存储 (${(adp.length/1024).toFixed(0)} KB)...`;
    const fd=new FormData();fd.append('file',new Blob([adp],{type:'application/octet-stream'}),slot+'.adp');
    const r=await fetch('/audio_upload?slot='+slot,{method:'POST',body:fd});
    m.textContent=r.ok?`🎉 已存入鱼缸存储 (${(adp.length/1024).toFixed(0)} KB)！退出小屋即可试听`:'写入失败(可能超出大小限制)';
    refreshStatus();
  }catch(e){m.textContent='解码或上传失败：'+e;}
}
async function sendCtrl(kv){
  const m=document.getElementById('cmsg');
  const body=Object.entries(kv).map(([k,v])=>`${k}=${encodeURIComponent(v)}`).join('&');
  try{const r=await fetch('/controls',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});m.textContent=r.ok?'✨ 已同步至鱼缸！':'同步失败';refreshStatus();}catch(e){m.textContent='连接已断开';}
}
function toggleMute(){
  const mb=document.getElementById('mbtn');
  const next=(mb.dataset.m==='1')?0:1;
  sendCtrl({muted:next});
}
async function delAu(slot,label){
  const m=document.getElementById('amsg');
  try{const r=await fetch('/audio_clear?slot='+slot,{method:'POST'});m.textContent=r.ok?`✨ 已删除${label}并恢复内置音轨！`:'删除失败';refreshStatus();}catch(e){m.textContent='连接已断开';}
}
async function clearAudio(){
  const slot=document.getElementById('auslot').value,m=document.getElementById('amsg');
  try{const r=await fetch('/audio_clear?slot='+slot,{method:'POST'});m.textContent=r.ok?'✨ 已恢复内置高音质默认音轨！':'操作失败';refreshStatus();}catch(e){m.textContent='连接已断开';}
}
</script></body></html>)HTML";

#endif // ARDUINO
} // namespace aquarium
