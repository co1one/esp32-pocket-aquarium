import assert from "node:assert/strict";
import { webcrypto } from "node:crypto";
import { readFileSync } from "node:fs";

globalThis.crypto ??= webcrypto;

const base = new URL("../docs/", import.meta.url);
const read = (name) => readFileSync(new URL(name, base));
const src =
  read("app.js").toString().replaceAll('from "./', 'from "' + base.href) +
  "\nexport { state, el, formatNowClockCommand, autoSyncTimeAfterFlash, runFlashPipeline, snapshotFlashJob, setStepState };";
const api = await import("data:text/javascript;base64," + Buffer.from(src).toString("base64"));

// Helper to create a realistic mock Web Serial port for post-flash clock sync tests
function makeMockPort({
  failOpenTimes = 0,
  ackOnWriteAttempt = 1,
  ackLine = "rtc date synced 2027-01-01 13:45:22 ok=1 days=12 quiet=0\n",
} = {}) {
  let openAttempts = 0;
  let closeCalls = 0;
  let isOpen = false;
  let writeCount = 0;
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

  const port = {
    get readable() {
      if (!isOpen) return null;
      return {
        getReader() {
          return {
            async read() {
              if (pendingChunks.length > 0) return { value: pendingChunks.shift(), done: false };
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
                setTimeout(() => pushChunk(ackLine), 5);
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

// 7. Step 5 label & hidden developer notes check in docs/index.html
{
  const html = read("index.html").toString();
  assert.match(html, /data-step="reset"[^>]*>.*重启校时/);
  assert.match(html, /id="manifestNotes"[^>]*class="[^"]*\bhidden\b/);
}

console.log("PASS round 11 post-flash auto RTC time sync (seconds precision, retries, non-fatal fallback)");
