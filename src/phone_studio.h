#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>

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

// Decodes hex-encoded 1-bit glyph payload posted by the phone studio HTML5 Canvas into `outBits`.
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

#ifdef ARDUINO
#include <WiFi.h>
#include <WebServer.h>

// Lightweight mobile-friendly HTML5 Phone Studio (works completely offline in SoftAP or home LAN!).
// Uses an embedded 160x18 HTML5 Canvas to pre-rasterize ANY Chinese/English/Emoji drift-bottle whisper
// into a tiny 360-byte 1-bit bitmap so the ESP32 displays any character with zero extra font ROM!
static const char kPhoneStudioHtml[] PROGMEM = R"HTML(<!doctype html>
<html lang="zh"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>口袋蜡笔鱼缸 · 手机小屋</title>
<style>
body{margin:0;padding:18px;font-family:-apple-system,BlinkMacSystemFont,"PingFang SC","Microsoft YaHei",sans-serif;background:#eef8f8;color:#272f4e}
.card{max-width:420px;margin:0 auto 14px;background:#fffaf0;border:2px solid #272f4e;border-radius:16px;padding:14px;box-shadow:0 4px 0 #c6e2e4}
h1{font-size:19px;margin:0 0 6px}h2{font-size:15px;margin:0 0 8px;color:#2c7080}
p{font-size:13px;margin:4px 0 10px;color:#4a6170;line-height:1.45}
img{width:100%;border-radius:10px;border:2px solid #272f4e;image-rendering:pixelated;background:#bfe8ee;display:block}
.btn{display:block;width:100%;box-sizing:border-box;text-align:center;padding:11px;margin-top:10px;border-radius:12px;border:2px solid #272f4e;font-weight:700;font-size:14px;text-decoration:none;color:#272f4e;background:#a8ecd4;cursor:pointer}
.btn.peach{background:#ffd8c2}.btn.sub{background:#e4f2f4;font-size:13px;padding:8px}
input[type=text]{width:100%;box-sizing:border-box;padding:10px;border-radius:10px;border:2px solid #272f4e;font-size:15px;background:#fff}
#msg{margin-top:8px;font-size:13px;font-weight:700;color:#267a5c;min-height:18px}
</style></head><body>
<div class="card">
<h1>🐟 口袋蜡笔鱼缸 · 手机小屋</h1>
<p>当前漂流瓶悄悄话：<b id="nc">0</b> / 4 条</p>
</div>
<div class="card">
<h2>📸 拍立得鱼缸合影</h2>
<img id="pic" src="/photo.bmp" alt="Aquarium Polaroid">
<a class="btn" href="/photo.bmp" download="aquarium_polaroid.bmp">保存合影到手机相册</a>
<button class="btn sub" onclick="document.getElementById('pic').src='/photo.bmp?t='+Date.now()">刷新最新画面</button>
</div>
<div class="card">
<h2>🍾 往漂流瓶写悄悄话</h2>
<p>支持任意中文、英文或符号（最多约10个汉字）。退出小屋后会立刻飘来一只漂流瓶，点开即可读到！</p>
<input id="txt" type="text" maxlength="24" placeholder="例如：今天也要开心哦~">
<canvas id="cv" width="160" height="18" style="display:none"></canvas>
<button class="btn peach" onclick="sendNote()">塞进漂流瓶</button>
<button class="btn sub" onclick="clearNotes()">清空全部悄悄话</button>
<div id="msg"></div>
</div>
<script>
async function refreshCount(){try{const r=await fetch('/status');const j=await r.json();document.getElementById('nc').textContent=j.notes;}catch(e){}}
refreshCount();
async function sendNote(){
  const t=document.getElementById('txt').value.trim();
  const m=document.getElementById('msg');
  if(!t){m.textContent='请先写一句悄悄话哦~';return;}
  const cv=document.getElementById('cv'),ctx=cv.getContext('2d');
  ctx.fillStyle='#fff';ctx.fillRect(0,0,160,18);
  ctx.fillStyle='#000';ctx.font='bold 13px "PingFang SC","Microsoft YaHei",sans-serif';
  ctx.textAlign='center';ctx.textBaseline='middle';
  ctx.fillText(t,80,9.5,156);
  const d=ctx.getImageData(0,0,160,18).data;
  let hex='';
  for(let y=0;y<18;y++){
    for(let bx=0;bx<20;bx++){
      let byte=0;
      for(let b=0;b<8;b++){
        const idx=((y*160)+(bx*8+b))*4;
        const lum=d[idx]*0.3+d[idx+1]*0.59+d[idx+2]*0.11;
        if(lum<155) byte|=(1<<(7-b));
      }
      hex+=(byte<16?'0':'')+byte.toString(16);
    }
  }
  const ascii=t.replace(/[^\x20-\x7e]/g,'').slice(0,24);
  const body='w=160&h=18&bits='+hex+'&ascii='+encodeURIComponent(ascii);
  try{
    const r=await fetch('/note',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});
    const txt=await r.text();
    m.textContent=r.ok?'✨ 已塞进漂流瓶！退出小屋即可在鱼缸里点开~':('发送失败: '+txt);
    document.getElementById('txt').value='';
    refreshCount();
  }catch(e){m.textContent='连接已断开';}
}
async function clearNotes(){
  const m=document.getElementById('msg');
  try{await fetch('/clear_notes',{method:'POST'});m.textContent='已清空全部悄悄话';refreshCount();}catch(e){}
}
</script></body></html>)HTML";

#endif // ARDUINO
} // namespace aquarium
