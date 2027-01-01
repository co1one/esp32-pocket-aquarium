import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import {
  detectFlasherEnvironment,
  buildCanonicalShareUrl,
  copyFlasherLink,
  classifyFlashError,
} from "../docs/compat.mjs";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const rootDir = path.resolve(__dirname, "..");

function makeEnv({
  ua = "",
  isSecureContext = true,
  hasSerial = false,
  policyAllowsSerial = undefined,
  mobileFlag = false,
  locationHref = "https://co1one.github.io/esp32-pocket-aquarium/",
  clipboardImpl = undefined,
} = {}) {
  let requestPortCalls = 0;
  const nav = {
    userAgent: ua,
    userAgentData: { mobile: mobileFlag },
  };
  if (hasSerial) {
    nav.serial = {
      requestPort: async () => {
        requestPortCalls += 1;
        throw new Error("Unexpected real requestPort in test");
      },
    };
  }
  if (clipboardImpl !== undefined) {
    nav.clipboard = clipboardImpl;
  }
  const doc = {};
  if (policyAllowsSerial !== undefined) {
    doc.permissionsPolicy = {
      allowsFeature: (name) => (name === "serial" ? policyAllowsSerial : true),
    };
  }
  const parsed = new URL(locationHref);
  return {
    env: {
      isSecureContext,
      navigator: nav,
      document: doc,
      location: {
        href: parsed.href,
        protocol: parsed.protocol,
        hostname: parsed.hostname,
      },
    },
    getRequestPortCalls: () => requestPortCalls,
  };
}

let passed = 0;
function check(name, fn) {
  fn();
  passed += 1;
}
async function checkAsync(name, fn) {
  await fn();
  passed += 1;
}

// ==================== Section 10.10 Matrix (21+ Scenarios) ====================

// 1. Desktop Chrome + Web Serial -> enabled (State A)
check("Desktop Chrome Web Serial", () => {
  const { env, getRequestPortCalls } = makeEnv({
    ua: "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36",
    hasSerial: true,
  });
  const r = detectFlasherEnvironment(env);
  assert.equal(r.canFlash, true);
  assert.equal(r.state, "supported");
  assert.equal(r.severity, "ok");
  assert.match(r.title, /支持网页烧录/);
  assert.equal(getRequestPortCalls(), 0);
});

// 2. Desktop Edge + Web Serial -> enabled (State A)
check("Desktop Edge Web Serial", () => {
  const { env, getRequestPortCalls } = makeEnv({
    ua: "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36 Edg/131.0.0.0",
    hasSerial: true,
  });
  const r = detectFlasherEnvironment(env);
  assert.equal(r.canFlash, true);
  assert.equal(r.state, "supported");
  assert.equal(getRequestPortCalls(), 0);
});

// 3. Other Web Serial browser (Opera / custom / even mobile with Web Serial!) -> enabled (State F, NO brand whitelist!)
check("Other Web Serial browser (no brand whitelist)", () => {
  for (const ua of [
    "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_0) AppleWebKit/537.36 Chrome/130.0.0.0 Safari/537.36 OPR/114.0.0.0",
    "CustomEmbeddedBrowser/2.0",
    "Mozilla/5.0 (Linux; Android 14; Pixel 8) AppleWebKit/537.36 Mobile CustomSerial/1.0",
  ]) {
    const { env, getRequestPortCalls } = makeEnv({ ua, hasSerial: true, mobileFlag: /Mobile/.test(ua) });
    const r = detectFlasherEnvironment(env);
    assert.equal(r.canFlash, true, `Must not block capable browser UA=${ua}`);
    assert.equal(r.state, "supported_other");
    assert.equal(getRequestPortCalls(), 0);
  }
});

// 4. WeChat Android built-in -> WeChat guide card (State B)
check("WeChat Android built-in", () => {
  const { env } = makeEnv({
    ua: "Mozilla/5.0 (Linux; Android 14; Pixel 8 Build/AP2A) AppleWebKit/537.36 (KHTML, like Gecko) Version/4.0 Chrome/126.0.0.0 Mobile Safari/537.36 MicroMessenger/8.0.50.2701 NetType/WIFI Language/zh_CN",
    hasSerial: false,
    mobileFlag: true,
  });
  const r = detectFlasherEnvironment(env);
  assert.equal(r.canFlash, false);
  assert.equal(r.state, "wechat");
  assert.equal(r.severity, "wechat");
  assert.equal(r.isWeChat, true);
  assert.equal(r.showCopyLink, true);
  assert.equal(r.showTutorialBtn, true);
  assert.ok(r.steps.length >= 5);
  assert.match(r.title, /微信内置浏览器/);
  assert.match(r.detail, /电脑/);
});

// 5. WeChat iOS built-in -> WeChat guide card (State B)
check("WeChat iOS built-in", () => {
  const { env } = makeEnv({
    ua: "Mozilla/5.0 (iPhone; CPU iPhone OS 17_6 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Mobile/15E148 MicroMessenger/8.0.50(0x18003237) NetType/WIFI Language/zh_CN",
    hasSerial: false,
    mobileFlag: true,
  });
  const r = detectFlasherEnvironment(env);
  assert.equal(r.canFlash, false);
  assert.equal(r.state, "wechat");
  assert.equal(r.severity, "wechat");
  assert.equal(r.showCopyLink, true);
});

// 6. WeChat Desktop built-in without Web Serial -> WeChat guide card (State B)
check("WeChat Desktop built-in without serial", () => {
  const { env } = makeEnv({
    ua: "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/107.0.0.0 Safari/537.36 NetType/WIFI MicroMessenger/7.0.20.1781(0x6700143B) WindowsWechat(0x63090a13)",
    hasSerial: false,
  });
  const r = detectFlasherEnvironment(env);
  assert.equal(r.canFlash, false);
  assert.equal(r.state, "wechat");
  assert.equal(r.severity, "wechat");
  assert.equal(r.showCopyLink, true);
});

// 7. QQ built-in without serial -> incompatible prompt
check("QQ built-in without serial", () => {
  const { env } = makeEnv({
    ua: "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 Chrome/110.0.0.0 Safari/537.36 QQBrowser/11.9",
    hasSerial: false,
  });
  const r = detectFlasherEnvironment(env);
  assert.equal(r.canFlash, false);
  assert.equal(r.state, "unsupported");
  assert.equal(r.isQQ, true);
  assert.match(r.detail, /Chrome|Edge/);
  assert.equal(r.showCopyLink, true);
});

// 8. Normal mobile browser without serial -> recommends desktop Chrome/Edge (State E)
check("Mobile Safari/Chrome without serial", () => {
  const { env } = makeEnv({
    ua: "Mozilla/5.0 (iPhone; CPU iPhone OS 17_6 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.6 Mobile/15E148 Safari/604.1",
    hasSerial: false,
    mobileFlag: true,
  });
  const r = detectFlasherEnvironment(env);
  assert.equal(r.canFlash, false);
  assert.equal(r.state, "mobile_unsupported");
  assert.match(r.detail, /电脑/);
  assert.match(r.detail, /Chrome|Edge/);
  assert.equal(r.showCopyLink, true);
});

// 9. Desktop Safari without Web Serial -> incompatible prompt (State C)
check("Desktop Safari without Web Serial", () => {
  const { env } = makeEnv({
    ua: "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_6) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.6 Safari/605.1.15",
    hasSerial: false,
  });
  const r = detectFlasherEnvironment(env);
  assert.equal(r.canFlash, false);
  assert.equal(r.state, "unsupported");
  assert.match(r.title, /不支持网页烧录/);
  assert.equal(r.showCopyLink, true);
});

// 10. Desktop Firefox without Web Serial -> incompatible prompt (State C)
check("Desktop Firefox without Web Serial", () => {
  const { env } = makeEnv({
    ua: "Mozilla/5.0 (X11; Ubuntu; Linux x86_64; rv:131.0) Gecko/20100101 Firefox/131.0",
    hasSerial: false,
  });
  const r = detectFlasherEnvironment(env);
  assert.equal(r.canFlash, false);
  assert.equal(r.state, "unsupported");
  assert.equal(r.showCopyLink, true);
});

// 11. Insecure context (HTTP non-localhost) -> State D
check("Insecure context", () => {
  const { env } = makeEnv({
    ua: "Mozilla/5.0 Chrome/131.0.0.0 Safari/537.36",
    isSecureContext: false,
    hasSerial: false,
    locationHref: "http://example.com/flasher/",
  });
  const r = detectFlasherEnvironment(env);
  assert.equal(r.canFlash, false);
  assert.equal(r.state, "insecure_context");
  assert.match(r.title, /安全要求/);
  assert.match(r.detail, /HTTPS/);
  assert.doesNotMatch(r.detail, /关闭.*安全保护.*可|chrome:\/\/flags/);
});

// 12. Secure localhost judged by actual capability (not rejected as http!)
check("Secure localhost capability detection", () => {
  const cap = makeEnv({
    ua: "Mozilla/5.0 Chrome/131.0.0.0 Safari/537.36",
    isSecureContext: true,
    hasSerial: true,
    locationHref: "http://localhost:8080/",
  });
  assert.equal(detectFlasherEnvironment(cap.env).canFlash, true);

  const nocap = makeEnv({
    ua: "Mozilla/5.0 Firefox/131.0",
    isSecureContext: true,
    hasSerial: false,
    locationHref: "http://localhost:8080/",
  });
  assert.equal(detectFlasherEnvironment(nocap.env).canFlash, false);
  assert.equal(detectFlasherEnvironment(nocap.env).state, "unsupported");
});

// 13. Permissions Policy disables serial -> clear permission prompt
check("Permissions Policy disables serial", () => {
  const { env } = makeEnv({
    ua: "Mozilla/5.0 Chrome/131.0.0.0 Safari/537.36",
    isSecureContext: true,
    hasSerial: true,
    policyAllowsSerial: false,
  });
  const r = detectFlasherEnvironment(env);
  assert.equal(r.canFlash, false);
  assert.equal(r.state, "policy_blocked");
  assert.equal(r.policyBlockedSerial, true);
  assert.match(r.detail, /权限|Permissions Policy/);
});

// 14..16. Share URL sanitization & Clipboard API (ok / missing / denied) + zero requestPort calls!
await checkAsync("Canonical share URL sanitization & Clipboard ok/missing/denied", async () => {
  const cleanUrl = buildCanonicalShareUrl(
    {
      href: "https://co1one.github.io/esp32-pocket-aquarium/?device=esp32s3&theme=dark&token=SECRET123&code=OAUTH&from=singlemessage&isappinstalled=0#auth=bad",
      protocol: "https:",
      hostname: "co1one.github.io",
    },
    "https://co1one.github.io/esp32-pocket-aquarium/"
  );
  assert.equal(cleanUrl, "https://co1one.github.io/esp32-pocket-aquarium/?device=esp32s3&theme=dark");
  assert.ok(!cleanUrl.includes("SECRET123") && !cleanUrl.includes("OAUTH") && !cleanUrl.includes("singlemessage"));

  // Localhost keeps local origin while stripping tokens
  const localUrl = buildCanonicalShareUrl(
    {
      href: "http://127.0.0.1:8765/?version=v43&token=dropme",
      protocol: "http:",
      hostname: "127.0.0.1",
    },
    "https://co1one.github.io/esp32-pocket-aquarium/"
  );
  assert.equal(localUrl, "http://127.0.0.1:8765/?version=v43");

  // 14. Clipboard API succeeds (and never touches requestPort!)
  let copiedText = "";
  const okEnv = makeEnv({
    hasSerial: true,
    clipboardImpl: {
      writeText: async (t) => {
        copiedText = t;
      },
    },
  });
  const rOk = await copyFlasherLink(cleanUrl, okEnv.env);
  assert.equal(rOk.ok, true);
  assert.equal(rOk.method, "clipboard");
  assert.equal(copiedText, cleanUrl);
  assert.match(rOk.message, /链接已复制/);
  assert.equal(okEnv.getRequestPortCalls(), 0);

  // 15. Clipboard API absent -> manual fallback (NEVER claims success!)
  const missingEnv = makeEnv({ hasSerial: false, clipboardImpl: undefined });
  const rMiss = await copyFlasherLink(cleanUrl, missingEnv.env);
  assert.equal(rMiss.ok, false);
  assert.equal(rMiss.method, "manual");
  assert.equal(rMiss.url, cleanUrl);
  assert.doesNotMatch(rMiss.message, /链接已复制/);

  // 16. Clipboard permission denied -> manual fallback (zero uncaught exception!)
  const deniedEnv = makeEnv({
    hasSerial: false,
    clipboardImpl: {
      writeText: async () => {
        const e = new Error("Write permission denied");
        e.name = "NotAllowedError";
        throw e;
      },
    },
  });
  const rDen = await copyFlasherLink(cleanUrl, deniedEnv.env);
  assert.equal(rDen.ok, false);
  assert.equal(rDen.method, "manual");
  assert.equal(rDen.url, cleanUrl);
  assert.doesNotMatch(rDen.message, /链接已复制/);
});

// 17..21. Error classification for all 8 required failure categories
check("All 8 Web Serial / flash error categories", () => {
  // Unsupported
  const eUnsup = classifyFlashError(new Error("no serial"), { canFlash: false });
  assert.equal(eUnsup.category, "unsupported");
  assert.equal(eUnsup.cancelled, false);

  // 17. User cancelled port selection (NOT a hardware fault!)
  const cancelErr = Object.assign(new Error("No port selected by the user."), { name: "NotFoundError" });
  const eCancel = classifyFlashError(cancelErr, { stage: "request-port", canFlash: true });
  assert.equal(eCancel.category, "cancelled");
  assert.equal(eCancel.cancelled, true);
  assert.match(eCancel.text, /已取消选择设备/);

  // 18. Serial port busy
  const busyErr = Object.assign(new Error("Failed to open serial port."), { name: "NetworkError" });
  const eBusy = classifyFlashError(busyErr, { stage: "connect", canFlash: true });
  assert.equal(eBusy.category, "port_busy");
  assert.match(eBusy.text, /占用/);
  assert.ok(eBusy.techDetail.includes("NetworkError"));

  // 19. Device disconnected mid-flash
  const discErr = Object.assign(new Error("The device has been lost."), { name: "NetworkError" });
  const eDisc = classifyFlashError(discErr, { stage: "write", canFlash: true, deviceLost: true });
  assert.equal(eDisc.category, "disconnected");
  assert.match(eDisc.text, /断开/);

  // 20. Firmware load failure
  const fwErr = new TypeError("Failed to fetch");
  const eFw = classifyFlashError(fwErr, { stage: "firmware", canFlash: true });
  assert.equal(eFw.category, "firmware_load");
  assert.match(eFw.text, /固件加载失败/);

  // Permissions / SecurityError
  const secErr = Object.assign(new Error("Access to serial disallowed by permissions policy"), { name: "SecurityError" });
  const eSec = classifyFlashError(secErr, { stage: "request-port", canFlash: true });
  assert.equal(eSec.category, "permission");
  assert.match(eSec.text, /未允许本页面访问串口/);

  // Connect / handshake failure
  const connErr = new Error("Failed to connect with the device");
  const eConn = classifyFlashError(connErr, { stage: "connect", canFlash: true });
  assert.equal(eConn.category, "connect_failed");
  assert.match(eConn.text, /USB 数据线/);

  // Unsupported/mismatched chip
  const chipErr = new Error("安全拦截：检测到连接的芯片是「ESP32-C3」，并非 ESP32-S3！");
  const eChip = classifyFlashError(chipErr, { stage: "verify-chip", canFlash: true });
  assert.equal(eChip.category, "unsupported_device");
  assert.match(eChip.text, /无法确认目标设备型号/);
});

// 21 & Extra Static Checks on docs/index.html + docs/app.js (JS failure fallback, disabled initial CTA, zero CDN, no auto requestPort)
check("Static HTML fallback, disabled initial CTA, guide anchor & zero auto-requestPort", () => {
  const html = fs.readFileSync(path.join(rootDir, "docs/index.html"), "utf8");
  const appJs = fs.readFileSync(path.join(rootDir, "docs/app.js"), "utf8");

  // Always-visible browser notice card exists BEFORE btnFlash and NOT hidden or collapsed
  const noticePos = html.indexOf('id="browserNoticeCard"');
  const compatPos = html.indexOf('id="compatBanner"');
  const flashBtnPos = html.indexOf('id="btnFlash"');
  assert.ok(noticePos > 0 && compatPos > noticePos && flashBtnPos > compatPos,
    "Browser notice and compat card must appear above flash button");
  assert.ok(html.includes("浏览器使用提示"));
  assert.ok(html.includes("Google Chrome") && html.includes("Microsoft Edge"));
  assert.ok(html.includes("微信") && html.includes("Web Serial"));
  assert.ok(html.includes("<noscript>"), "Must include static fallback if JS fails/disabled");

  // Flash & serial buttons start disabled in static HTML (no flash of enabled button!)
  assert.match(html, /id="btnFlash"[^>]*disabled/);
  assert.match(html, /id="btnSerialConnect"[^>]*disabled/);

  // Guide anchor exists so [查看烧录教程] never breaks
  assert.ok(html.includes('id="guideSection"'));
  assert.ok(html.includes('id="btnCopyShareLink"') && html.includes('id="manualCopyInput"'));

  // Zero external script/stylesheet CDNs (canonical metadata link is allowed)
  assert.doesNotMatch(html, /<script[^>]+https?:\/\//i);
  assert.doesNotMatch(html, /<link[^>]+rel=["']stylesheet["'][^>]+https?:\/\//i);

  // Guard against duplicate init() & verify requestPort is only called in user-triggered handlers
  assert.ok(appJs.includes("if (appInitialized) return;"));
  const initBlock = appJs.slice(appJs.indexOf("function init()"));
  assert.ok(!initBlock.includes("requestPort"), "init() must never auto-call requestPort()");
});

console.log(`[PASS] P1-B26 Web Flasher browser compatibility & WeChat UX suite (${passed} checks / 21+ matrix cases passed)`);
