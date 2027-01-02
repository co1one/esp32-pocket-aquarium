import assert from "node:assert/strict";
import { webcrypto } from "node:crypto";
import { readFileSync } from "node:fs";

globalThis.crypto ??= webcrypto;

const base = new URL("../docs/", import.meta.url);
const read = (name) => readFileSync(new URL(name, base));
const src =
  read("app.js").toString().replaceAll('from "./', 'from "' + base.href) +
  "\nexport { state, el, formatNowClockCommand, autoSyncTimeAfterFlash, runFlashPipeline, snapshotFlashJob, setStepState, updateBrowserCompatBanner, updateActionUI };";
const api = await import("data:text/javascript;base64," + Buffer.from(src).toString("base64"));

// Helper to create a realistic mock Web Serial port for post-flash clock sync tests
function makeMockPort({
  failOpenTimes = 0,
  ackOnWriteAttempt = 1,
  ackDelayMs = 5,
  closeStreamAfterMs = 0,
  ackLine = "rtc date synced 2027-01-01 13:45:22 ok=1 days=12 quiet=0\n",
} = {}) {
  let openAttempts = 0;
  let closeCalls = 0;
  let isOpen = false;
  let writeCount = 0;
  let streamClosed = false;
  const writes = [];
  const encoder = new TextEncoder();
  const pendingChunks = [];
  let waitResolver = null;

  const pushChunk = (text) => {
    const bytes = encoder.encode(text);
    if (waitResolver) {
      const r = waitResolver;
      waitResolver = null;
      r({ value: bytes, done: false });
    } else {
      pendingChunks.push(bytes);
    }
  };
  const closeStream = () => {
    streamClosed = true;
    if (waitResolver) {
      const r = waitResolver;
      waitResolver = null;
      r({ value: undefined, done: true });
    }
  };

  const port = {
    get readable() {
      if (!isOpen) return null;
      return {
        getReader() {
          return {
            async read() {
              if (pendingChunks.length > 0) return { value: pendingChunks.shift(), done: false };
              if (streamClosed) return { value: undefined, done: true };
              return await new Promise((resolve) => { waitResolver = resolve; });
            },
            async cancel() {
              if (waitResolver) {
                const r = waitResolver;
                waitResolver = null;
                r({ value: undefined, done: true });
              }
            },
            releaseLock() {},
          };
        },
      };
    },
    get writable() {
      if (!isOpen) return null;
      return {
        getWriter() {
          return {
            async write(bytes) {
              const s = new TextDecoder().decode(bytes);
              writes.push(s);
              writeCount++;
              if (ackOnWriteAttempt > 0 && writeCount === ackOnWriteAttempt) {
                setTimeout(() => pushChunk(ackLine), ackDelayMs);
              }
            },
            releaseLock() {},
          };
        },
      };
    },
    async open() {
      openAttempts++;
      if (openAttempts <= failOpenTimes) {
        throw new Error("Failed to open serial port (USB-CDC re-enumerating)");
      }
      isOpen = true;
      streamClosed = false;
      if (closeStreamAfterMs > 0) {
        setTimeout(closeStream, closeStreamAfterMs);
      }
    },
    async setSignals() {},
    async close() {
      closeCalls++;
      isOpen = false;
    },
    stats() {
      return { openAttempts, closeCalls, isOpen, writes };
    },
  };
  return port;
}

// 1. formatNowClockCommand emits strict seconds-precision "TYYYY-MM-DD HH:MM:SS\n"
{
  const d = new Date(2027, 0, 5, 9, 4, 7);
  const { cmd, display } = api.formatNowClockCommand(d);
  assert.equal(display, "2027-01-05 09:04:07");
  assert.equal(cmd, "T2027-01-05 09:04:07\n");
}

// 2. Happy path: board reboots, reopens at 115200, receives ok=1, closes cleanly
{
  const port = makeMockPort({ failOpenTimes: 0, ackOnWriteAttempt: 1 });
  const logs = [];
  const res = await api.autoSyncTimeAfterFlash(port, {
    waitBootMs: 5, openRetryMs: 5, maxWindowMs: 400, sendIntervalMs: 60,
    log: (m) => logs.push(m),
  });
  assert.equal(res.synced, true);
  assert.match(res.display, /^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}$/);
  assert.equal(port.stats().isOpen, false);
  assert.ok(port.stats().closeCalls >= 1);
  assert.match(port.stats().writes[0], /^T\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\n$/);
}

// 3. USB-CDC re-enumeration retry: open fails twice, succeeds on 3rd attempt, 2nd T-cmd acks!
{
  const port = makeMockPort({ failOpenTimes: 2, ackOnWriteAttempt: 2 });
  const res = await api.autoSyncTimeAfterFlash(port, {
    waitBootMs: 5, openRetries: 3, openRetryMs: 5, maxWindowMs: 500, sendIntervalMs: 40,
    log: () => {},
  });
  assert.equal(res.synced, true);
  assert.equal(port.stats().openAttempts, 3);
  assert.equal(port.stats().writes.length, 2);
  assert.equal(port.stats().isOpen, false);
}

// 4. Hardware RTC returns ok=0 -> returns synced=false gracefully without throwing & closes port
{
  const port = makeMockPort({
    ackOnWriteAttempt: 1,
    ackLine: "rtc date synced 2027-01-01 13:45:22 ok=0 days=12 quiet=0\n",
  });
  const res = await api.autoSyncTimeAfterFlash(port, {
    waitBootMs: 5, openRetryMs: 5, maxWindowMs: 300, sendIntervalMs: 50,
    log: () => {},
  });
  assert.equal(res.synced, false);
  assert.match(res.reason, /硬件时钟/);
  assert.equal(port.stats().isOpen, false);
}

// 5. Port fails to reopen permanently -> non-fatal synced=false, never throws!
{
  const port = makeMockPort({ failOpenTimes: 10 });
  const res = await api.autoSyncTimeAfterFlash(port, {
    waitBootMs: 5, openRetries: 2, openRetryMs: 5, maxWindowMs: 150, sendIntervalMs: 40,
    log: () => {},
  });
  assert.equal(res.synced, false);
  assert.equal(port.stats().openAttempts, 2);
  assert.equal(port.stats().isOpen, false);
}

// 6. Timeout with zero ack -> returns synced=false gracefully & closes port cleanly
{
  const port = makeMockPort({ ackOnWriteAttempt: 0 });
  const res = await api.autoSyncTimeAfterFlash(port, {
    waitBootMs: 5, openRetryMs: 5, maxWindowMs: 120, sendIntervalMs: 45,
    log: () => {},
  });
  assert.equal(res.synced, false);
  assert.equal(port.stats().isOpen, false);
  assert.ok(port.stats().writes.length >= 1);
}

// 6b. Delayed first-boot auto-format ack on 5th T-command still succeeds with default maxSendAttempts=5!
{
  const port = makeMockPort({ failOpenTimes: 3, ackOnWriteAttempt: 5 });
  const res = await api.autoSyncTimeAfterFlash(port, {
    waitBootMs: 5, openRetryMs: 5, maxWindowMs: 600, sendIntervalMs: 35,
    log: () => {},
  });
  assert.equal(res.synced, true);
  assert.equal(port.stats().openAttempts, 4);
  assert.equal(port.stats().writes.length, 5);
  assert.equal(port.stats().isOpen, false);
}

// 6c. Full maxWindowMs tail is honored even after maxSendAttempts finishes (no premature 1s truncation!),
//     and timeout vs early serial disconnect are distinguished accurately in logs!
{
  // Late ACK arrives 110ms after final attempt #2 (attempts finish at ~60ms, window=280ms -> MUST succeed!)
  const portLate = makeMockPort({ ackOnWriteAttempt: 2, ackDelayMs: 110 });
  const resLate = await api.autoSyncTimeAfterFlash(portLate, {
    waitBootMs: 5, openRetryMs: 5, maxSendAttempts: 2, sendIntervalMs: 30, maxWindowMs: 280,
    log: () => {},
  });
  assert.equal(resLate.synced, true);

  // Full timeout without stream disconnect MUST log "等待超时" (NEVER falsely "串口已断开"!)
  const portTo = makeMockPort({ ackOnWriteAttempt: 0 });
  const logsTo = [];
  const resTo = await api.autoSyncTimeAfterFlash(portTo, {
    waitBootMs: 5, openRetryMs: 5, maxSendAttempts: 2, sendIntervalMs: 25, maxWindowMs: 140,
    log: (m) => logsTo.push(m),
  });
  assert.equal(resTo.synced, false);
  assert.match(logsTo.join("\n"), /等待超时/);
  assert.doesNotMatch(logsTo.join("\n"), /串口已断开/);

  // Genuine early stream disconnect logs "串口已断开"
  const portDisc = makeMockPort({ ackOnWriteAttempt: 0, closeStreamAfterMs: 30 });
  const logsDisc = [];
  const resDisc = await api.autoSyncTimeAfterFlash(portDisc, {
    waitBootMs: 5, openRetryMs: 5, maxSendAttempts: 3, sendIntervalMs: 40, maxWindowMs: 300,
    log: (m) => logsDisc.push(m),
  });
  assert.equal(resDisc.synced, false);
  assert.match(logsDisc.join("\n"), /串口已断开/);
}

// 7. Step 5 label, hidden developer notes, and streamlined end-user UI checks
{
  const html = read("index.html").toString();
  assert.match(html, /data-step="reset"[^>]*>.*重启校时/);
  assert.match(html, /id="manifestNotes"[^>]*class="[^"]*\bhidden\b/);
  assert.match(html, /id="modeSummaryBar"[^>]*class="[^"]*\bhidden\b/);
  assert.match(html, /id="compatBanner"[^>]*class="[^"]*\bhidden\b/);
  assert.match(html, /赛博鱼缸/);
  assert.doesNotMatch(html, /口袋蜡笔|引导槽位/);

  // Verify supported browser hides both redundant browser cards, while WeChat shows only #compatBanner
  const makeEl = () => {
    const classes = new Set();
    return {
      textContent: "",
      innerHTML: "",
      className: "",
      disabled: false,
      inert: false,
      attributes: {},
      appendChild() {},
      setAttribute(k, v) { this.attributes[k] = v; },
      classList: {
        add(...xs) { for (const x of xs) classes.add(x); },
        remove(...xs) { for (const x of xs) classes.delete(x); },
        toggle(x, force) {
          if (force === undefined) classes.has(x) ? classes.delete(x) : classes.add(x);
          else if (force) classes.add(x);
          else classes.delete(x);
        },
        contains(x) { return classes.has(x); },
      },
    };
  };
  const docEl = makeEl();
  globalThis.document = { documentElement: docEl, createElement: makeEl, querySelectorAll: () => [] };
  for (const m of html.matchAll(/id="([^"]+)"/g)) api.el[m[1]] = makeEl();

  // Desktop Chrome with Web Serial -> zero redundant banners, default mode summary stays hidden, zero hex addresses in hint
  globalThis.window = {
    isSecureContext: true,
    navigator: {
      userAgent: "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 Chrome/131.0.0.0 Safari/537.36",
      serial: { requestPort: async () => {} },
    },
    location: { href: "https://co1one.github.io/esp32-pocket-aquarium/", protocol: "https:", hostname: "co1one.github.io" },
  };
  api.updateBrowserCompatBanner();
  assert.equal(api.el.browserNoticeCard.classList.contains("hidden"), true);
  assert.match(api.el.compatBanner.className, /\bhidden\b/);

  api.state.source = "online";
  api.state.manifestLoaded = true;
  api.state.settings = { mode: "upgrade", baudrate: 921600, md5Verify: true };
  api.updateActionUI();
  assert.equal(api.el.modeSummaryBar.classList.contains("hidden"), true);
  assert.doesNotMatch(api.el.flashSubHint.textContent, /0x[0-9a-f]+/i);

  // Switching to danger wipe mode surfaces the mode summary bar clearly
  api.state.settings = { mode: "wipe", baudrate: 921600, md5Verify: true };
  api.updateActionUI();
  assert.equal(api.el.modeSummaryBar.classList.contains("hidden"), false);

  // WeChat browser -> static fallback stays hidden, single tailored #compatBanner is shown
  globalThis.window = {
    isSecureContext: true,
    navigator: {
      userAgent: "Mozilla/5.0 (iPhone; CPU iPhone OS 17_6 like Mac OS X) Mobile MicroMessenger/8.0.50",
    },
    location: { href: "https://co1one.github.io/esp32-pocket-aquarium/", protocol: "https:", hostname: "co1one.github.io" },
  };
  api.updateBrowserCompatBanner();
  assert.equal(api.el.browserNoticeCard.classList.contains("hidden"), true);
  assert.doesNotMatch(api.el.compatBanner.className, /\bhidden\b/);
  assert.match(api.el.compatBanner.className, /\bcompat-wechat\b/);
  delete globalThis.window;
}

// 8. Failure banner replug guidance: shown ONLY for USB/serial/connect failures, never for cancel or network errors
{
  const { classifyFlashError } = await import("../docs/compat.mjs");
  for (const [err, ctx] of [
    [new Error("Failed to connect with the device"), { stage: "connect", canFlash: true }],
    [Object.assign(new Error("The device has been lost."), { name: "NetworkError" }), { stage: "write", canFlash: true, deviceLost: true }],
    [Object.assign(new Error("Failed to open serial port."), { name: "NetworkError" }), { stage: "connect", canFlash: true }],
    [new Error("Flash MD5 mismatch"), { stage: "md5", canFlash: true }],
    [new Error("unexpected serial error"), { stage: "write", canFlash: true }],
  ]) {
    const res = classifyFlashError(err, ctx);
    assert.equal(res.suggestReplug, true, `Expected suggestReplug=true for ${res.category}`);
    assert.match(res.quickTip, /重新插/);
  }
  for (const [err, ctx] of [
    [Object.assign(new Error("No port selected by the user."), { name: "NotFoundError" }), { stage: "request-port", canFlash: true }],
    [new TypeError("Failed to fetch"), { stage: "firmware", canFlash: true }],
    [new Error("固件 SHA-256 摘要不匹配，请重新下载。"), { stage: "firmware", canFlash: true }],
    [new Error("安全拦截：检测到连接的芯片是「ESP32-C3」，并非 ESP32-S3！"), { stage: "verify-chip", canFlash: true }],
    [new Error("设备当前无法执行所选的硬件 MD5 校验，已在写入前停止。"), { stage: "verify-chip", canFlash: true }],
  ]) {
    const res = classifyFlashError(err, ctx);
    assert.equal(res.suggestReplug, false, `Expected suggestReplug=false for ${res.category}`);
    assert.equal(res.quickTip, "");
  }
  const css = read("styles.css").toString();
  assert.match(css, /\.result-quick-tip\b/);
  const html = read("index.html").toString();
  assert.match(html, /重新插上/);
}

console.log("PASS round 11 post-flash auto RTC time sync (seconds precision, retries, non-fatal fallback)");
