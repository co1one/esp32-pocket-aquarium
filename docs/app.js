import {
  ESPLoader,
  Transport,
  USB_JTAG_SERIAL_PID,
} from "./vendor/esptool-js.mjs";
import SparkMD5 from "./vendor/spark-md5.mjs";
import { deflate as pakoDeflate } from "./vendor/pako.mjs";
import {
  detectFlasherEnvironment,
  buildCanonicalShareUrl,
  copyFlasherLink,
  classifyFlashError,
  compareFirmwareVersions,
} from "./compat.mjs?v=4394-4";

const THEME_STORAGE_KEY = "aquarium_flasher_theme";
const ESP_IMAGE_MAGIC = 0xe9;
const ESP32_S3_CHIP_ID = 9;
const MAX_APP0_BYTES = 3145728; // 0x300000 (3 MB app0 partition)
const BOOT_APP0_OFFSET = 0xe000;
const APP0_OFFSET = 0x10000;
const BOOTLOADER_OFFSET = 0x0;
const PARTITIONS_OFFSET = 0x8000;
const MAX_SERIAL_LOG_LINES = 450;

const CHIP_ID_NAMES = {
  0: "ESP32",
  2: "ESP32-S2",
  5: "ESP32-C3",
  9: "ESP32-S3",
  12: "ESP32-C2",
  13: "ESP32-C6",
  16: "ESP32-H2",
  18: "ESP32-P4",
  23: "ESP32-C5",
};

const state = {
  source: "online", // "online" | "local"
  manifest: null,
  manifestLoaded: false,
  localApp: null, // { name, bytes, md5, compressedBytes }
  localBootApp0: null, // { bytes, md5, source }
  settings: {
    mode: "upgrade", // "upgrade" | "init4" | "wipe"
    baudrate: 921600,
    md5Verify: true,
  },
  isFlashing: false,
  loadingInputs: 0,
  env: null,
  copyResetTimer: null,
  flashLogs: [],
  serial: {
    port: null,
    reader: null,
    writer: null,
    readLoopPromise: null,
    closing: false,
    connected: false,
    lines: [],
    lastHealthJson: null,
    versionVerdict: null,
    metrics: {
      fw: null,
      fps: null,
      renderUs: null,
      heap: null,
      cpu: null,
      bat: null,
    },
  },
};

const el = {};

function $(id) {
  return document.getElementById(id);
}

function sleep(ms) {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

function formatBytes(bytes) {
  if (!Number.isFinite(bytes) || bytes < 0) return "--";
  if (bytes < 1024) return `${bytes} B`;
  if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`;
  return `${(bytes / (1024 * 1024)).toFixed(2)} MB`;
}

function formatDateTime(iso) {
  if (!iso) return "--";
  const dt = new Date(iso);
  if (Number.isNaN(dt.getTime())) return String(iso);
  const pad = (n) => String(n).padStart(2, "0");
  return `${dt.getFullYear()}-${pad(dt.getMonth() + 1)}-${pad(dt.getDate())} ${pad(dt.getHours())}:${pad(dt.getMinutes())}`;
}

function formatNowClockCommand(now = new Date()) {
  const pad = (n) => String(n).padStart(2, "0");
  const stamp = `${now.getFullYear()}-${pad(now.getMonth() + 1)}-${pad(now.getDate())} ${pad(now.getHours())}:${pad(now.getMinutes())}:${pad(now.getSeconds())}`;
  return { cmd: `T${stamp}\n`, display: stamp };
}

function uint8ToBinaryString(bytes) {
  const chunks = [];
  const CHUNK = 32768;
  for (let i = 0; i < bytes.length; i += CHUNK) {
    const slice = bytes.subarray(i, Math.min(i + CHUNK, bytes.length));
    chunks.push(String.fromCharCode.apply(null, slice));
  }
  return chunks.join("");
}

/**
 * Hardware Flash MD5 callback for esptool-js writeFlash().
 * Handles both binary strings and Uint8Array buffers cleanly via SparkMD5.hashBinary().
 */
export function calculateFlashMd5(data) {
  if (typeof data === "string") {
    return SparkMD5.hashBinary(data);
  }
  const bytes = data instanceof Uint8Array ? data : new Uint8Array(data);
  return SparkMD5.hashBinary(uint8ToBinaryString(bytes));
}

/**
 * Validates an ESP32-S3 application binary header:
 * - byte 0 === 0xE9 (esp_image_header_t.magic)
 * - uint16 LE at offset 12 === 9 (ESP_CHIP_ID_ESP32S3)
 * - 64 KB <= size <= 3,145,728 B (3 MB app0 partition)
 */
export function validateEsp32S3AppBinary(bytes) {
  if (!(bytes instanceof Uint8Array) || bytes.length < 24) {
    return { ok: false, reason: "文件过小或为空，不是有效的 ESP32-S3 固件文件。" };
  }
  if (bytes.length > MAX_APP0_BYTES) {
    return {
      ok: false,
      reason: `固件体积 (${formatBytes(bytes.length)}) 超过 app0 分区上限 3.00 MB (${MAX_APP0_BYTES.toLocaleString()} 字节)。`,
    };
  }
  if (bytes.length < 65536) {
    return {
      ok: false,
      reason: `固件体积 (${formatBytes(bytes.length)}) 异常偏小，请确认选中的是完整的 aquarium.ino.bin。`,
    };
  }
  const magic = bytes[0];
  if (magic !== ESP_IMAGE_MAGIC) {
    return {
      ok: false,
      reason: `文件头魔数校验失败（期望 0xE9，实际 0x${magic.toString(16).padStart(2, "0").toUpperCase()}）。请确认选择的是 aquarium.ino.bin，而非压缩包或分区表。`,
    };
  }
  const chipId = bytes[12] | (bytes[13] << 8);
  if (chipId !== ESP32_S3_CHIP_ID) {
    const otherName = CHIP_ID_NAMES[chipId] || `未知芯片 ID=${chipId}`;
    return {
      ok: false,
      reason: `目标芯片不匹配！该固件头标记为 ${otherName} (chip_id=${chipId})，而非 ESP32-S3 (chip_id=9)，已拦截防止变砖。`,
    };
  }
  const reason = imageError(bytes, true);
  if (reason) return { ok: false, reason };
  return { ok: true, magic, chipId, size: bytes.length };
}

// Standard ESP-IDF images emitted by this project's build. The checksum occupies
// the final byte of a 16-byte block, followed by an optional SHA-256 digest.
function imageError(bytes, app) {
  const count = bytes[1];
  if (bytes.length < 24 || count < 1 || count > 16 || bytes[23] > 1) return "固件段数或摘要标志无效。";
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  let pos = 24;
  let checksum = 0xef;
  for (let i = 0; i < count; i++) {
    if (pos + 8 > bytes.length) return "固件段头不完整。";
    const size = view.getUint32(pos + 4, true);
    pos += 8;
    if (size % 4 || size > bytes.length - pos) return "固件段长度异常，文件可能已损坏或截断。";
    if (app && !i && (size < 4 || view.getUint32(pos, true) !== 0xabcd5432)) {
      return "缺少应用描述符，请选择单独的 aquarium.ino.bin。";
    }
    const end = pos + size;
    while (pos < end) checksum ^= bytes[pos++];
  }
  const last = pos | 15;
  if (bytes.length !== last + 1 + bytes[23] * 32) return "固件长度不符，请重新下载完整的单分区文件。";
  return bytes[last] === checksum ? "" : "固件段校验失败，请重新下载。";
}

async function verifyImageDigest(bytes) {
  if (!bytes[23]) return;
  if (!globalThis.crypto?.subtle) throw new Error("无法校验 SHA-256，请使用电脑 Chrome 通过 HTTPS 打开。");
  const digest = new Uint8Array(await globalThis.crypto.subtle.digest("SHA-256", bytes.subarray(0, -32)));
  if (!digest.every((v, i) => v === bytes[bytes.length - 32 + i])) {
    throw new Error("固件 SHA-256 摘要不匹配，请重新下载。");
  }
}

async function verifyExpectedSha256(bytes, expectedHex, label = "固件文件") {
  const expected = String(expectedHex || "").trim().toLowerCase();
  if (!expected) return;
  if (!globalThis.crypto?.subtle) {
    throw new Error(`无法校验 ${label} SHA-256，请使用电脑 Chrome 通过 HTTPS 打开。`);
  }
  const digest = new Uint8Array(await globalThis.crypto.subtle.digest("SHA-256", bytes));
  const got = Array.from(digest, (b) => b.toString(16).padStart(2, "0")).join("");
  if (got !== expected) {
    throw new Error(`${label} SHA-256 校验失败（期望 ${expected.slice(0, 12)}…，实际 ${got.slice(0, 12)}…）`);
  }
}

function validateSupportingPart(id, bytes) {
  if (!(bytes instanceof Uint8Array) || bytes.length === 0) {
    throw new Error(`${id} 固件文件为空`);
  }
  if (id === "otadata") {
    if (bytes.length !== 8192) {
      throw new Error(`boot_app0.bin 长度异常 (${bytes.length} B，期望 8192 B)`);
    }
  } else if (id === "partitions") {
    if (bytes.length > 4096 || bytes[0] !== 0xaa || bytes[1] !== 0x50) {
      throw new Error("partitions.bin 分区表头校验失败 (期望 0xAA 0x50)");
    }
  } else if (id === "bootloader") {
    const chipId = bytes.length >= 14 ? (bytes[12] | (bytes[13] << 8)) : -1;
    if (bytes[0] !== ESP_IMAGE_MAGIC || chipId !== ESP32_S3_CHIP_ID) {
      throw new Error(`bootloader.bin 芯片头校验失败 (magic=0x${bytes[0]?.toString(16)}, chip_id=${chipId})`);
    }
  }
}

/* ==================== Theme ==================== */

function applyTheme(theme) {
  const next = theme === "dark" ? "dark" : "light";
  document.documentElement.setAttribute("data-theme", next);
  try {
    localStorage.setItem(THEME_STORAGE_KEY, next);
  } catch (_) {}
  if (el.themeIcon) {
    el.themeIcon.textContent = next === "dark" ? "☀️" : "🌙";
  }
}

function initTheme() {
  const current = document.documentElement.getAttribute("data-theme") || "light";
  if (el.themeIcon) {
    el.themeIcon.textContent = current === "dark" ? "☀️" : "🌙";
  }
  el.btnThemeToggle.addEventListener("click", () => {
    const cur = document.documentElement.getAttribute("data-theme") || "light";
    applyTheme(cur === "dark" ? "light" : "dark");
  });
}

/* ==================== Browser Compatibility ==================== */

function refreshEnvironment() {
  state.env = detectFlasherEnvironment(typeof window !== "undefined" ? window : globalThis);
  return state.env;
}

function isWebSerialSupported() {
  if (!state.env) refreshEnvironment();
  return Boolean(state.env && state.env.canFlash);
}

function getShareableFlasherUrl() {
  const canonicalEl = typeof document !== "undefined"
    ? document.querySelector('link[rel="canonical"]')
    : null;
  const canonicalHref = canonicalEl ? canonicalEl.getAttribute("href") || "" : "";
  return buildCanonicalShareUrl(typeof window !== "undefined" ? window.location : null, canonicalHref);
}

function updateBrowserCompatBanner() {
  const env = refreshEnvironment();
  if (typeof document !== "undefined" && document.documentElement) {
    document.documentElement.classList.toggle("serial-ready", Boolean(env.canFlash));
  }
  // Once JS is running, hide the static fallback notice so we never show two stacked browser cards.
  if (el.browserNoticeCard) {
    el.browserNoticeCard.classList.add("hidden");
  }
  if (!el.compatBanner) return;

  // On supported desktop Chrome/Edge, keep the top clean instead of showing a redundant "browser supported" banner.
  if (env.canFlash) {
    el.compatBanner.className = "card compat-status-card compat-ok hidden";
    el.compatBanner.setAttribute("role", "status");
    if (el.copyLinkFeedback) el.copyLinkFeedback.classList.add("hidden");
    if (el.manualCopyBox) el.manualCopyBox.classList.add("hidden");
    return;
  }

  const sevClass = env.severity === "wechat"
    ? "compat-wechat"
    : env.severity === "danger"
      ? "compat-danger"
      : "compat-warn";

  el.compatBanner.className = `card compat-status-card ${sevClass}`;
  el.compatBanner.setAttribute("role", "alert");

  if (el.compatIcon) {
    // Avoid duplicating leading ⚠️ / ✓ symbols already included in env.title
    const hasLeadingMark = /^[⚠️✓✅]/.test(env.title);
    el.compatIcon.classList.toggle("hidden", hasLeadingMark);
    el.compatIcon.textContent = env.canFlash
      ? "✅"
      : env.state === "wechat"
        ? "⚠️"
        : env.severity === "danger"
          ? "🔒"
          : "🧭";
  }
  if (el.compatTitle) {
    el.compatTitle.textContent = env.title;
  }
  if (el.compatDetail) {
    el.compatDetail.textContent = env.detail;
  }

  if (el.compatSteps) {
    el.compatSteps.textContent = "";
    if (Array.isArray(env.steps) && env.steps.length > 0) {
      for (const step of env.steps) {
        const li = document.createElement("li");
        li.textContent = step;
        el.compatSteps.appendChild(li);
      }
      el.compatSteps.classList.remove("hidden");
    } else {
      el.compatSteps.classList.add("hidden");
    }
  }

  if (el.compatActions) {
    const showAnyAction = Boolean(env.showCopyLink || env.showTutorialBtn);
    el.compatActions.classList.toggle("hidden", !showAnyAction);
    if (el.btnCopyShareLink) {
      el.btnCopyShareLink.classList.toggle("hidden", !env.showCopyLink);
      el.btnCopyShareLink.textContent = env.state === "wechat" ? "📋 复制更新链接" : "📋 复制链接";
    }
    if (el.btnOpenGuide) {
      el.btnOpenGuide.classList.toggle("hidden", !env.showTutorialBtn);
    }
  }

  if (env.canFlash) {
    if (el.copyLinkFeedback) el.copyLinkFeedback.classList.add("hidden");
    if (el.manualCopyBox) el.manualCopyBox.classList.add("hidden");
  }
}

let copySequence = 0;
async function handleCopyShareLinkClick() {
  const seq = ++copySequence;
  clearTimeout(state.copyResetTimer);
  const label = state.env?.state === "wechat" ? "📋 复制更新链接" : "📋 复制链接";
  el.btnCopyShareLink.textContent = label;
  el.copyLinkFeedback.classList.add("hidden");
  const shareUrl = getShareableFlasherUrl();
  const res = await copyFlasherLink(shareUrl, typeof window !== "undefined" ? window : globalThis);

  if (seq !== copySequence) return;

  if (el.copyLinkFeedback) {
    el.copyLinkFeedback.textContent = res.message;
    el.copyLinkFeedback.className = `copy-feedback${res.ok ? "" : " warn"}`;
    el.copyLinkFeedback.classList.remove("hidden");
  }

  if (res.ok) {
    if (el.manualCopyBox) el.manualCopyBox.classList.add("hidden");
    if (el.btnCopyShareLink) {
      el.btnCopyShareLink.textContent = "✓ 链接已复制";
      state.copyResetTimer = setTimeout(() => {
        if (el.btnCopyShareLink) el.btnCopyShareLink.textContent = label;
        if (el.copyLinkFeedback) el.copyLinkFeedback.classList.add("hidden");
        state.copyResetTimer = null;
      }, 3600);
    }
  } else {
    if (el.manualCopyBox && el.manualCopyInput) {
      el.manualCopyInput.value = res.url || shareUrl;
      el.manualCopyBox.classList.remove("hidden");
      try {
        el.manualCopyInput.focus({ preventScroll: true });
        el.manualCopyInput.select();
        el.manualCopyInput.setSelectionRange(0, el.manualCopyInput.value.length);
      } catch (_) {}
    }
  }
}

function scrollToFlasherGuide() {
  if (el.helpTutorial) {
    el.helpTutorial.open = true;
  }
  if (!el.guideSection) return;
  try {
    el.guideSection.scrollIntoView({ behavior: "smooth", block: "start" });
    el.guideSection.focus({ preventScroll: true });
  } catch (_) {
    try { el.guideSection.scrollIntoView(); } catch (_) {}
  }
}

/* ==================== Online Manifest & Local File ==================== */

function setSource(source) {
  if (state.isFlashing) return;
  state.source = source === "local" ? "local" : "online";
  const isOnline = state.source === "online";
  el.tabOnline.classList.toggle("active", isOnline);
  el.tabOnline.setAttribute("aria-selected", String(isOnline));
  el.tabLocal.classList.toggle("active", !isOnline);
  el.tabLocal.setAttribute("aria-selected", String(!isOnline));
  el.panelOnline.classList.toggle("hidden", !isOnline);
  el.panelLocal.classList.toggle("hidden", isOnline);
  if (!isOnline && !state.localBootApp0) {
    preloadBundledBootApp0();
  }
  updateActionUI();
}

function renderManifest(manifest) {
  el.manifestVersion.textContent = manifest.version || "V--";
  if (el.manifestChip) el.manifestChip.textContent = manifest.chipFamily || "ESP32-S3";
  el.manifestBuiltAt.textContent = `更新于 ${formatDateTime(manifest.builtAt)}`;
  if (el.manifestNotes) {
    el.manifestNotes.textContent = "";
    el.manifestNotes.classList.add("hidden");
  }

  if (el.manifestFileBadges) {
    el.manifestFileBadges.textContent = "";
    const list = Array.isArray(manifest.parts) ? manifest.parts : [];
    for (const part of list) {
      const pill = document.createElement("span");
      const isCore = part.id === "app0" || part.id === "otadata";
      pill.className = isCore ? "pill mint" : "pill";
      pill.textContent = `${part.file} @ ${part.offsetHex} (${formatBytes(part.size)})`;
      pill.title = `MD5: ${part.md5 || "--"}`;
      el.manifestFileBadges.appendChild(pill);
    }
  }
}

// Never start a task against stale input while a replacement is still loading.
async function withInputLock(load) {
  if (state.isFlashing || pendingWipe) return;
  ++state.loadingInputs;
  updateActionUI();
  try {
    await load();
  } finally {
    --state.loadingInputs;
    updateActionUI();
  }
}

let manifestRequest = 0;
function fetchManifest(options) {
  return withInputLock(() => loadManifest(options, ++manifestRequest));
}

async function loadManifest({ autoFallbackToLocal = false } = {}, request) {
  el.manifestLoading.classList.remove("hidden");
  el.manifestLoaded.classList.add("hidden");
  el.manifestError.classList.add("hidden");

  try {
    const resp = await fetch("firmware/manifest.json", { cache: "no-cache" });
    if (!resp.ok) {
      throw new Error(`HTTP ${resp.status} ${resp.statusText}`);
    }
    const data = await resp.json();
    if (request !== manifestRequest) return;
    if (!data || !Array.isArray(data.parts) || data.parts.length === 0) {
      throw new Error("manifest.json 缺少有效的 parts 分区列表");
    }
    state.manifest = data;
    state.manifestLoaded = true;
    renderManifest(data);
    el.manifestLoading.classList.add("hidden");
    el.manifestLoaded.classList.remove("hidden");
  } catch (err) {
    if (request !== manifestRequest) return;
    state.manifest = null;
    state.manifestLoaded = false;
    el.manifestLoading.classList.add("hidden");
    el.manifestError.classList.remove("hidden");
    el.manifestErrorDetail.textContent = "请检查网络连接后重试，或点击改用本地固件文件。";
    if (autoFallbackToLocal) {
      setSource("local");
    }
  }
  updateActionUI();
}

async function preloadBundledBootApp0(manifest = state.manifest) {
  try {
    const bootMeta = manifest?.parts?.find((p) => p.id === "otadata");
    const url = bootMeta?.cacheHash
      ? `firmware/boot_app0.bin?v=${encodeURIComponent(bootMeta.cacheHash)}`
      : "firmware/boot_app0.bin";
    const resp = await fetch(url, { cache: "no-cache" });
    if (!resp.ok) {
      throw new Error(`HTTP ${resp.status}`);
    }
    const bytes = new Uint8Array(await resp.arrayBuffer());
    validateSupportingPart("otadata", bytes);
    const md5 = calculateFlashMd5(bytes);
    if (bootMeta?.md5 && bootMeta.md5.toLowerCase() !== md5) {
      throw new Error("boot_app0.bin MD5 与 manifest 不一致");
    }
    if (bootMeta?.sha256) {
      await verifyExpectedSha256(bytes, bootMeta.sha256, "boot_app0.bin");
    }
    state.localBootApp0 = { bytes, md5, source: "firmware/boot_app0.bin" };
  } catch (_) {
    state.localBootApp0 = null;
  }
  renderLocalBootPairBadge();
  return state.localBootApp0;
}

function renderLocalBootPairBadge() {
  if (!state.localApp) {
    el.localBootAppBadge.classList.add("hidden");
    return;
  }
  el.localBootAppBadge.classList.remove("hidden");
  if (state.localBootApp0) {
    el.localBootAppBadge.classList.remove("warn");
    el.localBootAppBadge.textContent =
      `✓ 已自动配对内置 firmware/boot_app0.bin @ 0xe000 (8.0 KB · MD5 ${state.localBootApp0.md5.slice(0, 10)}...) — 即使设备曾通过无线 OTA 运行在 app1 槽位也会安全切回 app0！`;
  } else {
    el.localBootAppBadge.classList.add("warn");
    el.localBootAppBadge.textContent =
      "⚠️ 未能读取同源 firmware/boot_app0.bin（例如离线双击打开 HTML）；仅将写入 0x10000 (app0)。若设备此前用无线 OTA 升级过，建议通过 Web 页面打开以自动配对 boot_app0.bin。";
  }
}

let localRequest = 0;
function handleLocalFile(file) {
  return withInputLock(() => loadLocalFile(file, ++localRequest));
}

async function loadLocalFile(file, request) {
  if (!file || state.isFlashing) return;
  state.localApp = null;
  el.localFileInfo.className = "local-result";
  el.localFileInfo.textContent = `正在校验 ${file.name}…`;
  renderLocalBootPairBadge();
  let bytes, check;
  try {
    if (file.size > MAX_APP0_BYTES) throw new Error("文件超过 app0 分区上限 3 MB。");
    bytes = new Uint8Array(await file.arrayBuffer());
    if (request !== localRequest) return;
    check = validateEsp32S3AppBinary(bytes);
    if (check.ok) await verifyImageDigest(bytes);
  } catch (err) {
    check = { ok: false, reason: err?.message || "文件读取失败，请重新选择。" };
  }
  if (request !== localRequest || state.isFlashing) return;

  el.localFileInfo.classList.remove("hidden");
  el.localFileInfo.textContent = "";

  if (!check.ok) {
    state.localApp = null;
    el.localFileInfo.className = "local-result invalid";
    const title = document.createElement("strong");
    title.textContent = `❌ 固件校验未通过：${file.name}`;
    const desc = document.createElement("div");
    desc.className = "mono-small";
    desc.textContent = check.reason;
    el.localFileInfo.append(title, desc);
    renderLocalBootPairBadge();
    updateActionUI();
    return;
  }

  const md5 = calculateFlashMd5(bytes);
  // Pre-estimate zlib level-9 transfer size via self-hosted pako
  let compressedBytes = null;
  try {
    compressedBytes = pakoDeflate(bytes, { level: 9 }).length;
  } catch (_) {}

  state.localApp = {
    name: file.name,
    bytes,
    md5,
    compressedBytes,
  };

  el.localFileInfo.className = "local-result valid";
  const topRow = document.createElement("div");
  topRow.className = "local-row";

  const left = document.createElement("strong");
  left.textContent = `✓ ${file.name}`;

  const badgeRow = document.createElement("div");
  badgeRow.className = "pills";
  const chipPill = document.createElement("span");
  chipPill.className = "pill mint";
  chipPill.textContent = "ESP32-S3 ✓ (0xE9 / ID=9)";
  const sizePill = document.createElement("span");
  sizePill.className = "pill sky";
  sizePill.textContent = compressedBytes
    ? `${formatBytes(bytes.length)} (压缩传输约 ${formatBytes(compressedBytes)})`
    : formatBytes(bytes.length);
  badgeRow.append(chipPill, sizePill);
  topRow.append(left, badgeRow);

  const md5Row = document.createElement("div");
  md5Row.className = "mono-small";
  md5Row.textContent = `MD5: ${md5} · 目标地址: 0x10000 (app0)`;

  el.localFileInfo.append(topRow, md5Row);

  if (!state.localBootApp0) {
    await preloadBundledBootApp0();
  } else {
    renderLocalBootPairBadge();
  }
  updateActionUI();
}

/* ==================== Settings & Action UI ==================== */

function updateActionUI() {
  for (const control of [el.btnOpenSettings, el.btnSaveSettings, el.btnResetSettings, el.btnResetModeQuick,
    el.tabOnline, el.tabLocal, el.btnBackOnline, el.localFileInput, el.btnRefreshManifest, el.btnRetryManifest,
    el.btnSwitchToLocal, el.baudSelect, el.chkMd5Verify, ...document.querySelectorAll('input[name="flashMode"]')]) {
    if (control) control.disabled = state.isFlashing;
  }
  if (el.dropZone) el.dropZone.inert = state.isFlashing;
  const { mode, baudrate, md5Verify } = state.settings;
  const isCustomAdvanced = mode !== "upgrade" || baudrate !== 921600 || !md5Verify;
  if (el.modeSummaryBar) {
    el.modeSummaryBar.classList.toggle("hidden", !isCustomAdvanced);
  }

  // Mode summary badges (shown only when user switched away from default safe mode)
  el.baudSummaryBadge.textContent = `${baudrate} bps`;
  el.md5SummaryBadge.textContent = md5Verify ? "完整校验 ON" : "完整校验 OFF";
  el.md5SummaryBadge.className = md5Verify ? "pill sky" : "pill peach";

  if (mode === "upgrade") {
    el.modeSummaryBadge.textContent = "🛡️ 日常无损升级";
    el.modeSummaryBadge.className = "pill mint";
    el.dataSafetyBadge.textContent = "保留相册与存档";
    el.dataSafetyBadge.className = "pill star";
    el.btnFlash.className = "btn-hero mint";
    el.btnFlashLabel.textContent = state.isFlashing
      ? "⏳ 正在升级，请勿拔掉数据线..."
      : "⚡ 一键无损升级";
    el.flashSubHint.textContent =
      "不会清除拍立得相册、小鱼记录与 Wi-Fi 设置，升级完成后自动同步时间。";
  } else if (mode === "init4") {
    el.modeSummaryBadge.textContent = "🧩 全新板 4 分区初始化";
    el.modeSummaryBadge.className = "pill sky";
    el.dataSafetyBadge.textContent = "保留相册与存档";
    el.dataSafetyBadge.className = "pill star";
    el.btnFlash.className = "btn-hero sky";
    el.btnFlashLabel.textContent = state.isFlashing
      ? "⏳ 正在初始化写入，请勿拔线..."
      : "🧩 全新板首次初始化";
    el.flashSubHint.textContent =
      "高级模式：将写入完整系统引导与主程序，个人相册与养鱼记录仍会保留。";
  } else {
    el.modeSummaryBadge.textContent = "⚠️ 彻底清空并重装";
    el.modeSummaryBadge.className = "pill coral";
    el.dataSafetyBadge.textContent = "将清空全部照片与存档";
    el.dataSafetyBadge.className = "pill coral";
    el.btnFlash.className = "btn-hero coral";
    el.btnFlashLabel.textContent = state.isFlashing
      ? "⏳ 正在清空并重装，请勿拔线..."
      : "🔥 清空数据并重装（慎选）";
    el.flashSubHint.textContent =
      "⚠️ 危险模式：将永久清空全部照片、养鱼记录与 Wi-Fi 设置（点击后需二次确认）。";
  }

  const hasFirmware =
    (state.source === "online" && state.manifestLoaded) ||
    (state.source === "local" && Boolean(state.localApp));
  const serialOk = isWebSerialSupported();
  if (!serialOk && !state.isFlashing) {
    el.btnFlashLabel.textContent =
      (state.env && state.env.ctaDisabledLabel) || "当前环境暂不支持直接烧录";
  }
  const disabled = state.isFlashing || state.loadingInputs > 0 || !serialOk || !hasFirmware;
  el.btnFlash.disabled = disabled;
  el.btnFlash.setAttribute("aria-disabled", String(disabled));
}

/* ==================== Flash Progress & Logging ==================== */

function resetProgressUI() {
  state.flashLogs = [];
  el.flashLogOutput.textContent = "";
  el.progressPanel.classList.remove("hidden");
  el.flashResultBanner.classList.add("hidden");
  el.progressBarFill.classList.toggle("danger", state.settings.mode === "wipe");
  setProgress(0, "请在浏览器弹窗中选择鱼缸设备...");
  setStepState("connect", "active");
  for (const key of ["verify-chip", "write", "md5", "reset"]) {
    setStepState(key, "");
  }
}

function setStepState(stepName, status) {
  const node = el.stepTrack.querySelector(`[data-step="${stepName}"]`);
  if (!node) return;
  node.classList.remove("active", "done", "error", "skipped");
  if (stepName === "md5") node.lastElementChild.textContent = status === "skipped" ? "已跳过校验" : "校验完整";
  if (status) node.classList.add(status);
}

function setProgress(percent, text) {
  const pct = Math.max(0, Math.min(100, Math.round(percent)));
  el.progressBarFill.style.width = `${pct}%`;
  el.progressBarWrap.setAttribute("aria-valuenow", String(pct));
  el.progressPercentText.textContent = `${pct}%`;
  if (text) {
    el.progressStatusText.textContent = text;
  }
}

function appendFlashLog(line) {
  const clean = String(line).replace(/\r/g, "");
  state.flashLogs.push(clean);
  el.flashLogOutput.textContent += `${clean}\n`;
  el.flashLogOutput.scrollTop = el.flashLogOutput.scrollHeight;
}

function showFlashResult(ok, title, detail, offerClockShortcut = false, techDetail = "", neutral = false, quickTip = "") {
  const kindClass = neutral ? "neutral" : (ok ? "success" : "error");
  el.flashResultBanner.className = `result-banner ${kindClass}`;
  el.flashResultBanner.setAttribute("role", ok || neutral ? "status" : "alert");
  el.flashResultBanner.textContent = "";

  const left = document.createElement("div");
  const strong = document.createElement("strong");
  strong.textContent = title;
  const p = document.createElement("div");
  p.className = "small-muted";
  p.textContent = detail;
  left.append(strong, p);

  if (!ok && !neutral && quickTip) {
    const tip = document.createElement("div");
    tip.className = "result-quick-tip";
    tip.textContent = quickTip;
    left.append(tip);
  }

  if (!ok && !neutral && techDetail) {
    const det = document.createElement("details");
    det.className = "tech-error-details";
    const sum = document.createElement("summary");
    sum.textContent = "展开原始技术错误详情（供排查参考）";
    const pre = document.createElement("pre");
    pre.textContent = techDetail;
    det.append(sum, pre);
    left.append(det);
  }

  el.flashResultBanner.appendChild(left);

  if (ok && offerClockShortcut) {
    const shortcutBtn = document.createElement("button");
    shortcutBtn.type = "button";
    shortcutBtn.className = "btn-pill sky";
    shortcutBtn.textContent = "🕒 手动同步时间";
    shortcutBtn.addEventListener("click", () => {
      openSerialDrawer(true);
    });
    el.flashResultBanner.appendChild(shortcutBtn);
  }
  el.flashResultBanner.classList.remove("hidden");
}

/* ==================== Fetch & Assemble Flash Payload ==================== */

async function fetchPartBinary(part) {
  const url = part.cacheHash
    ? `${part.path}?v=${encodeURIComponent(part.cacheHash)}`
    : part.path;
  appendFlashLog(`[下载] 正在获取 ${part.file} (${formatBytes(part.size)}) ...`);
  const resp = await fetch(url, { cache: "no-cache" });
  if (!resp.ok) {
    throw new Error(`无法下载 ${part.file}: HTTP ${resp.status}`);
  }
  const bytes = new Uint8Array(await resp.arrayBuffer());
  if (part.size && part.size !== bytes.length) throw new Error(`${part.file} 下载长度与清单不符`);
  if (part.id === "app0") {
    const check = validateEsp32S3AppBinary(bytes);
    if (!check.ok) throw new Error(check.reason);
  } else {
    validateSupportingPart(part.id, bytes);
    if (part.id === "bootloader") {
      const reason = imageError(bytes, false);
      if (reason) throw new Error(reason);
    }
  }
  if (part.id === "app0" || part.id === "bootloader") await verifyImageDigest(bytes);
  if (part.sha256) {
    await verifyExpectedSha256(bytes, part.sha256, part.file || part.id);
  }
  if (part.md5) {
    const gotMd5 = calculateFlashMd5(bytes);
    if (gotMd5 !== part.md5.toLowerCase()) {
      throw new Error(`${part.file} 下载 MD5 校验失败（期望 ${part.md5}，实际 ${gotMd5}）`);
    }
    appendFlashLog(`[校验] ${part.file} 下载完整性通过 (MD5 ${gotMd5}${part.sha256 ? " · SHA-256 ✓" : ""})`);
  }
  return bytes;
}

async function prepareFlashParts(job) {
  const mode = job.settings.mode;
  const needsAll4 = mode === "init4" || mode === "wipe";

  if (job.source === "online") {
    if (!job.manifest) {
      throw new Error("在线固件清单尚未加载");
    }
    const selectedSpecs = needsAll4
      ? job.manifest.parts
      : (Array.isArray(job.manifest.upgradeParts) && job.manifest.upgradeParts.length > 0
          ? job.manifest.upgradeParts
          : job.manifest.parts.filter((p) => p.offset === BOOT_APP0_OFFSET || p.offset === APP0_OFFSET));

    const results = [];
    for (const spec of selectedSpecs) {
      const data = await fetchPartBinary(spec);
      results.push({
        id: spec.id,
        label: spec.file,
        address: spec.offset,
        offsetHex: spec.offsetHex || `0x${spec.offset.toString(16)}`,
        data,
      });
    }
    return results;
  }

  // Local .bin drop mode
  if (!job.localApp) {
    throw new Error("请先拖入或选择一个有效的 ESP32-S3 aquarium.ino.bin 文件");
  }
  const recheck = validateEsp32S3AppBinary(job.localApp.bytes);
  if (!recheck.ok) {
    throw new Error(recheck.reason);
  }
  await verifyImageDigest(job.localApp.bytes);

  const results = [];
  if (needsAll4) {
    // Pair bundled bootloader, partitions, boot_app0 from same-origin firmware/
    const supportSpecs = [
      { id: "bootloader", file: "aquarium.ino.bootloader.bin", path: "firmware/aquarium.ino.bootloader.bin", offset: BOOTLOADER_OFFSET, offsetHex: "0x0" },
      { id: "partitions", file: "aquarium.ino.partitions.bin", path: "firmware/aquarium.ino.partitions.bin", offset: PARTITIONS_OFFSET, offsetHex: "0x8000" },
      { id: "otadata", file: "boot_app0.bin", path: "firmware/boot_app0.bin", offset: BOOT_APP0_OFFSET, offsetHex: "0xe000" },
    ];
    for (const s of supportSpecs) {
      const manifestPart = job.manifest?.parts?.find((p) => p.id === s.id);
      const spec = manifestPart ? { ...s, size: manifestPart.size, md5: manifestPart.md5, cacheHash: manifestPart.cacheHash } : { ...s, size: 0 };
      try {
        const data = await fetchPartBinary(spec);
        results.push({ id: s.id, label: s.file, address: s.offset, offsetHex: s.offsetHex, data });
      } catch (err) {
        throw new Error(`4 分区模式需要同源配套文件 ${s.file}，加载失败 (${err.message})。若离线单文件升级请切换回「日常无损升级」。`);
      }
    }
  } else {
    // Default upgrade mode: automatically pair bundled firmware/boot_app0.bin @ 0xe000
    const boot = job.localBootApp0 || await preloadBundledBootApp0(job.manifest);
    if (boot) {
      appendFlashLog(`[配对] 自动加入 boot_app0.bin @ 0xe000 (MD5 ${boot.md5})，确保 OTA app1 槽位切回 app0`);
      results.push({
        id: "otadata",
        label: "boot_app0.bin",
        address: BOOT_APP0_OFFSET,
        offsetHex: "0xe000",
        data: boot.bytes,
      });
    } else {
      appendFlashLog("[提示] 未找到同源 firmware/boot_app0.bin，本次仅写入 0x10000 (app0)");
    }
  }

  results.push({
    id: "app0",
    label: job.localApp.name,
    address: APP0_OFFSET,
    offsetHex: "0x10000",
    data: job.localApp.bytes,
  });
  return results;
}

/* ==================== Hardware Reset & Core Flash Flow ==================== */

const ESPRESSIF_VID = 0x303a;

async function hardResetSerialPort(port) {
  if (!port) return false;
  try {
    if (!port.readable && !port.writable) return false;
    await port.setSignals({ dataTerminalReady: false, requestToSend: true });
    await sleep(100);
    await port.setSignals({ dataTerminalReady: false, requestToSend: false });
    return true;
  } catch (err) {
    appendFlashLog(`[复位提示] 硬件复位信号发送失败: ${err.message || err}`);
    return false;
  }
}

async function autoSyncTimeAfterFlash(port, options = {}) {
  if (!port || typeof port.open !== "function") {
    return { synced: false, display: "", reason: "串口对象不可重连" };
  }
  const waitBootMs = Number.isFinite(options.waitBootMs) ? options.waitBootMs : 1200;
  const openRetries = Number.isFinite(options.openRetries) ? options.openRetries : 4;
  const openRetryMs = Number.isFinite(options.openRetryMs) ? options.openRetryMs : 450;
  const maxWindowMs = Number.isFinite(options.maxWindowMs) ? options.maxWindowMs : 6500;
  const sendIntervalMs = Number.isFinite(options.sendIntervalMs) ? options.sendIntervalMs : 1100;
  const maxSendAttempts = Number.isFinite(options.maxSendAttempts) ? options.maxSendAttempts : 5;
  const log = typeof options.log === "function" ? options.log : appendFlashLog;

  if (waitBootMs > 0) await sleep(waitBootMs);

  let opened = false;
  let lastOpenErr = null;
  for (let i = 0; i < openRetries; i++) {
    try {
      if (port.readable || port.writable) {
        try { await port.close(); } catch (_) {}
      }
      await port.open({ baudRate: 115200 });
      opened = true;
      break;
    } catch (err) {
      lastOpenErr = err;
      if (i + 1 < openRetries && openRetryMs > 0) await sleep(openRetryMs);
    }
  }
  if (!opened) {
    const reason = lastOpenErr?.message || String(lastOpenErr || "串口暂未就绪");
    log(`[校时] 设备重启后未能自动回连串口（不影响固件烧录）：${reason}`);
    return { synced: false, display: "", reason };
  }

  let reader = null;
  let writer = null;
  let synced = false;
  let hwFailed = false;
  let lastDisplay = "";
  let ackLine = "";
  let timedOut = false;
  let streamEnded = false;

  try {
    try {
      await port.setSignals({ dataTerminalReady: false, requestToSend: false });
    } catch (_) {}

    if (!port.writable) {
      return { synced: false, display: "", reason: "串口写入通道不可用" };
    }
    writer = port.writable.getWriter();
    reader = port.readable ? port.readable.getReader() : null;

    const decoder = new TextDecoder("utf-8", { fatal: false });
    let pending = "";
    let doneReading = false;
    const deadline = Date.now() + maxWindowMs;

    const readTask = (async () => {
      if (!reader) return;
      try {
        while (!doneReading && Date.now() < deadline) {
          const remaining = Math.max(10, deadline - Date.now());
          const chunk = await Promise.race([
            reader.read(),
            sleep(remaining).then(() => ({ timeout: true })),
          ]);
          if (chunk?.timeout) {
            timedOut = true;
            break;
          }
          if (chunk?.done) {
            if (!doneReading) streamEnded = true;
            break;
          }
          if (chunk?.value) {
            pending += decoder.decode(chunk.value, { stream: true });
            const lines = pending.split(/\r?\n/);
            pending = lines.pop() || "";
            for (const raw of lines) {
              const line = raw.trim();
              if (!line) continue;
              if (/rtc date synced\b/i.test(line)) {
                ackLine = line;
                if (/\bok=1\b/i.test(line)) {
                  synced = true;
                  doneReading = true;
                  return;
                }
                if (/\bok=0\b/i.test(line)) {
                  hwFailed = true;
                  doneReading = true;
                  return;
                }
              }
            }
          }
        }
      } catch (_) {
        if (!doneReading) streamEnded = true;
      }
    })();

    const encoder = new TextEncoder();
    for (let attempt = 0; attempt < maxSendAttempts && !synced && !hwFailed && !streamEnded && Date.now() < deadline; attempt++) {
      const { cmd, display } = formatNowClockCommand();
      lastDisplay = display;
      try {
        await writer.write(encoder.encode(cmd));
        log(`[校时] 已发送电脑时间 (${display})，等待设备确认...`);
      } catch (writeErr) {
        streamEnded = true;
        log(`[校时] 发送时间指令失败：${writeErr?.message || writeErr}`);
        break;
      }
      const waitEnd = Math.min(deadline, Date.now() + sendIntervalMs);
      while (!synced && !hwFailed && !streamEnded && Date.now() < waitEnd) {
        await sleep(Math.min(50, Math.max(10, waitEnd - Date.now())));
      }
    }
    // Honor the full maxWindowMs deadline after the last send attempt instead of truncating the final window!
    while (!synced && !hwFailed && !streamEnded && Date.now() < deadline) {
      await sleep(Math.min(50, Math.max(10, deadline - Date.now())));
    }
    if (!synced && !hwFailed && !streamEnded && Date.now() >= deadline) {
      timedOut = true;
    }

    doneReading = true;
    if (reader) {
      await reader.cancel().catch(() => {});
    }
    await Promise.race([readTask, sleep(150)]);

    if (synced) {
      log(`[校时] 设备时间同步成功：${lastDisplay}`);
      return { synced: true, display: lastDisplay, ackLine };
    }
    if (hwFailed) {
      log(`[校时] 设备硬件时钟写入未确认（${ackLine}），不影响固件烧录。`);
      return { synced: false, display: lastDisplay, reason: "设备硬件时钟写入未确认" };
    }
    log(`[校时] 未在等待窗口内收到校时确认（${streamEnded ? "串口已断开" : "等待超时"}），不影响固件烧录。`);
    return { synced: false, display: lastDisplay, reason: "未收到设备校时回显" };
  } finally {
    if (reader) {
      try { await reader.cancel(); } catch (_) {}
      try { reader.releaseLock(); } catch (_) {}
    }
    try { if (writer) writer.releaseLock(); } catch (_) {}
    try { if (opened || port.readable || port.writable) await port.close(); } catch (_) {}
  }
}

function summarizeBootEcho(bytes) {
  if (!bytes || bytes.length === 0) {
    return "收到 0 字节（芯片未回传引导日志）";
  }
  const text = new TextDecoder("utf-8", { fatal: false }).decode(bytes);
  const bootMatch = text.match(/boot:(0x[0-9a-fA-F]+)([\s\S]*?waiting for download)?/i);
  if (bootMatch) {
    const modeHex = bootMatch[1];
    if (bootMatch[2]) {
      return `检测到 ${modeHex} (已进入 DOWNLOAD 下载模式 ✓，共 ${bytes.length} B)`;
    }
    return `检测到 ${modeHex} (普通启动模式，未进入下载模式，共 ${bytes.length} B)`;
  }
  const clean = text.replace(/[\x00-\x1f\x7f-\x9f]+/g, " ").trim().slice(0, 72);
  return `收到 ${bytes.length} B: ${clean || "(二进制数据)"}`;
}

function createSmartUsbJtagReset(transport, port, logFn, onSignalError, preferNoResetFirst = false, onSoftBootAck = null) {
  let attempt = 0;

  async function safeSetSignals(sigObj) {
    try {
      await port.setSignals(sigObj);
      if ("dataTerminalReady" in sigObj) transport._DTR_state = sigObj.dataTerminalReady;
      if ("requestToSend" in sigObj) transport._RTS_state = sigObj.requestToSend;
      return true;
    } catch (err) {
      onSignalError(err);
      logFn(`[信号警告] setSignals(${JSON.stringify(sigObj)}) 异常: ${err?.message || err}`);
      return false;
    }
  }

  async function drainStaleRx(ms = 140) {
    try {
      await transport.drainInput(35, ms);
    } catch (_) {
      transport.flushInput();
    }
  }

  async function trySoftDownloadBoot() {
    if (!port?.writable) return false;
    try {
      await drainStaleRx(120);
      const w = port.writable.getWriter();
      try {
        await w.write(new TextEncoder().encode("!AQUA_BOOT_DL\n"));
      } finally {
        w.releaseLock();
      }
      const deadline = Date.now() + 480;
      while (Date.now() < deadline) {
        const peekText = new TextDecoder("utf-8", { fatal: false }).decode(transport.peek());
        if (peekText.includes("AQUA_BOOT_DL_ACK")) {
          if (typeof onSoftBootAck === "function") onSoftBootAck();
          logFn("[握手] 固件已响应软进下载模式 (AQUA_BOOT_DL_ACK)，等待原生 ROM 引导就绪...");
          await sleep(460);
          return true;
        }
        if (/waiting for download/i.test(peekText)) {
          return true;
        }
        await sleep(25);
      }
    } catch (err) {
      logFn(`[软握手提示] ${err?.message || err}（自动回退至 USB-JTAG 脉冲复位）`);
    }
    return false;
  }

  async function atomicUsbJtagPulse(d1, d2, d3, d4, settleMs) {
    // Clean USB-Serial-JTAG sequence with explicit (DTR=1,RTS=1) corner dwell
    // so Linux cdc_acm / macOS / Windows usbser.sys never coalesce (1,0)->(0,1).
    await drainStaleRx(110);
    await safeSetSignals({ dataTerminalReady: false, requestToSend: false });
    await sleep(d1);
    await safeSetSignals({ dataTerminalReady: true, requestToSend: false });
    await sleep(d2);
    await safeSetSignals({ dataTerminalReady: true, requestToSend: true });
    await sleep(d3);
    await safeSetSignals({ dataTerminalReady: false, requestToSend: true });
    await sleep(d4);
    await safeSetSignals({ dataTerminalReady: false, requestToSend: false });
    await sleep(settleMs);
  }

  async function sequentialUsbJtagPulse(settleMs) {
    // Exact esptool.py USBJTAGSerialReset ordering (DTR=false before RTS=false at end)
    transport.flushInput();
    try {
      await transport.setRTS(false);
      await transport.setDTR(false);
      await sleep(100);
      await transport.setDTR(true);
      await transport.setRTS(false);
      await sleep(100);
      await transport.setRTS(true);
      await sleep(40);
      await transport.setDTR(false);
      await transport.setRTS(true);
      await sleep(120);
      await transport.setDTR(false);
      await transport.setRTS(false);
      await sleep(settleMs);
    } catch (err) {
      onSignalError(err);
      logFn(`[信号警告] 序列复位异常: ${err?.message || err}`);
    }
  }

  async function classicEnIo0Pulse(settleMs) {
    transport.flushInput();
    await safeSetSignals({ dataTerminalReady: false, requestToSend: true });
    await sleep(100);
    await safeSetSignals({ dataTerminalReady: true, requestToSend: false });
    await sleep(80);
    await safeSetSignals({ dataTerminalReady: false, requestToSend: false });
    await sleep(settleMs);
  }

  return {
    async reset() {
      const idx = attempt++;
      if (idx === 0) {
        if (preferNoResetFirst) {
          logFn("[握手] 自愈探测 #1：芯片可能已处于下载模式，先无复位直连探测...");
          await sleep(140);
        } else {
          logFn("[握手] 尝试 #1：清空旧串口缓冲并请求固件软进下载模式...");
          const softOk = await trySoftDownloadBoot();
          if (!softOk) {
            logFn("[握手] 尝试 #1b：ESP32-S3 原生 USB-JTAG 原子复位序列...");
            await atomicUsbJtagPulse(100, 100, 40, 120, 180);
          }
        }
      } else if (idx === 1) {
        if (preferNoResetFirst) {
          logFn("[握手] 自愈探测 #2：请求固件软进下载模式 / USB-JTAG 原子复位...");
          const softOk = await trySoftDownloadBoot();
          if (!softOk) {
            await atomicUsbJtagPulse(100, 100, 40, 120, 180);
          }
        } else {
          logFn("[握手] 尝试 #2：无复位直接探测（兼容已进入下载模式或手动 BOOT+RST）...");
          await sleep(160);
        }
      } else if (idx === 2) {
        logFn("[握手] 尝试 #3：esptool.py 兼容分步 USB-JTAG 复位序列...");
        await sequentialUsbJtagPulse(200);
      } else if (idx === 3) {
        logFn("[握手] 尝试 #4：无复位直接探测...");
        await sleep(160);
      } else if (idx === 4) {
        logFn("[握手] 尝试 #5：长脉宽 USB-JTAG 复位（兼容慢速 USB Hub / 虚拟机）...");
        await atomicUsbJtagPulse(150, 150, 60, 150, 240);
      } else if (idx === 5) {
        logFn("[握手] 尝试 #6：经典 EN/IO0 复位回退...");
        await classicEnIo0Pulse(200);
      } else {
        logFn(`[握手] 尝试 #${idx + 1}：无复位直接探测...`);
        await sleep(180);
      }
      logFn(`[芯片回显] ${summarizeBootEcho(transport.peek())}`);
    },
  };
}

function translateWebSerialError(err, ctx = {}) {
  return classifyFlashError(err, {
    ...ctx,
    canFlash: isWebSerialSupported(),
  });
}

// Capture inputs before the first await. Loaded files and manifests are replaced, never mutated.
function snapshotFlashJob() {
  return Object.freeze({
    settings: Object.freeze({ ...state.settings }),
    source: state.source, manifest: state.manifest,
    localApp: state.localApp, localBootApp0: state.localBootApp0,
  });
}

function validateTaskParts(job, parts) {
  const mode = job.settings.mode;
  const expected = mode === "upgrade"
    ? (job.source === "local" && parts.length === 1 ? ["app0"] : ["otadata", "app0"])
    : ["bootloader", "partitions", "otadata", "app0"];
  const offsets = { bootloader: BOOTLOADER_OFFSET, partitions: PARTITIONS_OFFSET,
    otadata: BOOT_APP0_OFFSET, app0: APP0_OFFSET };
  if (!["upgrade", "init4", "wipe"].includes(mode) || (mode === "wipe" && !job.confirmed) ||
      parts.length !== expected.length ||
      !expected.every(id => parts.some(p => p.id === id && p.address === offsets[id] && p.data?.length))) {
    throw new Error("烧录任务与分区清单不一致，已停止。");
  }
}

async function runFlashPipeline(job) {
  if (state.isFlashing || state.loadingInputs) return;
  if (!isWebSerialSupported()) {
    updateBrowserCompatBanner();
    updateActionUI();
    return;
  }

  if (!job || (job.settings.mode === "wipe" && !job.confirmed)) return;
  state.isFlashing = true;
  updateSerialButtons();
  updateActionUI();
  resetProgressUI();

  let port = null;
  let transport = null;
  let esploader = null;
  let resetAttempted = false;
  let signalError = null;
  let lastSyncErr = "";
  let softBootSent = false;
  let clearedDownloadLatch = false;
  let deviceLost = false;
  let currentStage = "request-port";
  const startedAt = performance.now();

  try {
    appendFlashLog(`[准备] 烧录模式=${job.settings.mode} · 期望波特率=${job.settings.baudrate} · 硬件MD5校验=${job.settings.md5Verify ? "ON" : "OFF"}`);

    // 1. Prompt user for serial port (must happen directly inside user gesture!)
    currentStage = "request-port";
    port = await navigator.serial.requestPort();
    if (state.serial.connected) await disconnectSerialConsole("已释放诊断串口。");
    const portInfo = port.getInfo ? port.getInfo() : {};
    const vidHex = portInfo.usbVendorId ? `0x${portInfo.usbVendorId.toString(16).padStart(4, "0")}` : "N/A";
    const pidHex = portInfo.usbProductId ? `0x${portInfo.usbProductId.toString(16).padStart(4, "0")}` : "N/A";
    const isNativeJtag = portInfo.usbProductId === USB_JTAG_SERIAL_PID &&
      (!portInfo.usbVendorId || portInfo.usbVendorId === ESPRESSIF_VID);
    appendFlashLog(`[串口] 已选择设备 VID=${vidHex} PID=${pidHex}${isNativeJtag ? " (原生 ESP32-S3 USB-JTAG/CDC)" : ""}`);

    // 2. Fetch / validate all firmware binaries before touching the chip
    currentStage = "firmware";
    setProgress(4, "正在准备固件文件...");
    const parts = await prepareFlashParts(job);
    validateTaskParts(job, parts);
    const totalUncompressed = parts.reduce((sum, p) => sum + p.data.length, 0);
    appendFlashLog(`[清单] 共 ${parts.length} 个分区待写入，合计 ${formatBytes(totalUncompressed)}`);

    // 3. Connect & run ESP32-S3 RAM stub (with automatic port-reopen self-heal on first-open stream stall!)
    currentStage = "connect";
    setProgress(10, "正在连接鱼缸设备...");
    const effectiveBaudrate = isNativeJtag ? 115200 : job.settings.baudrate;
    if (isNativeJtag && job.settings.baudrate !== 115200) {
      appendFlashLog("[串口] 原生 ESP32-S3 USB-JTAG 走全速 USB 通道，自动跳过串口重开改波特率以防断连。");
    }

    const terminal = {
      clean() {},
      writeLine(data) {
        if (data !== undefined && data !== null && String(data).trim() !== "") {
          appendFlashLog(`[esptool] ${String(data)}`);
        }
      },
      write(data) {
        if (data !== undefined && data !== null && String(data).trim() !== "") {
          appendFlashLog(`[esptool] ${String(data).trimEnd()}`);
        }
      },
    };

    const buildLoaderForPort = (preferNoResetFirst = false) => {
      const t = new Transport(port, false);
      t.setDeviceLostCallback(() => {
        deviceLost = true;
        appendFlashLog("[串口警告] 检测到 USB 设备断开或重新枚举！");
      });
      let allowSyncPreambleSkip = false;
      const origRead = t.read.bind(t);
      t.read = async function patchedRead(timeout) {
        if (!allowSyncPreambleSkip) return origRead(timeout);
        const deadline = Date.now() + Math.max(150, timeout || 100);
        while (Date.now() < deadline) {
          if (t.buffer.length > 0) {
            const idx = t.buffer.indexOf(t.SLIP_END);
            if (idx === 0) return origRead(Math.max(50, deadline - Date.now()));
            if (idx > 0) {
              t.buffer = t.buffer.subarray(idx);
              return origRead(Math.max(50, deadline - Date.now()));
            }
            t.buffer = new Uint8Array(0);
          }
          await sleep(2);
        }
        return origRead(20);
      };
      const loader = new ESPLoader({
        transport: t,
        baudrate: effectiveBaudrate,
        romBaudrate: 115200,
        terminal,
        resetConstructors: {
          usbJTAGSerialReset: (tr) => createSmartUsbJtagReset(
            tr, port, appendFlashLog, (e) => { signalError = e; }, preferNoResetFirst, () => { softBootSent = true; }
          ),
        },
      });
      const origSync = loader.sync.bind(loader);
      loader.sync = async function patchedSync() {
        allowSyncPreambleSkip = true;
        try {
          return await origSync();
        } catch (e) {
          lastSyncErr = e?.message || String(e);
          await sleep(50);
          throw e;
        } finally {
          allowSyncPreambleSkip = false;
        }
      };
      return { t, loader };
    };

    let chipDesc = "";
    for (let pass = 0; pass < 2; ++pass) {
      const built = buildLoaderForPort(pass > 0);
      transport = built.t;
      esploader = built.loader;
      try {
        chipDesc = await esploader.main("default_reset");
        break;
      } catch (connErr) {
        const msg = String(connErr?.message || connErr || "");
        const canSelfHeal = pass === 0 && !signalError &&
          (/failed to connect|serial data stream stopped|timed out|invalid head/i.test(msg) ||
           /serial data stream stopped/i.test(lastSyncErr));
        if (!canSelfHeal) throw connErr;
        appendFlashLog("[串口自愈] 检测到首次连接流中断，自动关闭并重开同一串口重试（无需拔插 USB）...");
        try { await transport.disconnect(); } catch (_) {}
        try { if (port && (port.readable || port.writable)) await port.close(); } catch (_) {}
        await sleep(450);
        lastSyncErr = "";
      }
    }
    setStepState("connect", "done");
    currentStage = "verify-chip";
    setStepState("verify-chip", "active");
    setProgress(18, "正在确认鱼缸设备型号...");

    // 4. Strict ESP32-S3 chip safety check BEFORE erasing or writing a single byte!
    const detectedName = String(esploader.chip?.CHIP_NAME || chipDesc || "").trim();
    appendFlashLog(`[芯片] 识别结果: CHIP_NAME="${detectedName}" (${chipDesc})`);
    if (!detectedName.toUpperCase().includes("ESP32-S3")) {
      setStepState("verify-chip", "error");
      throw new Error(`安全拦截：检测到连接的芯片是「${detectedName || "未知芯片"}」，并非 ESP32-S3！已安全中止，未擦除或写入任何数据。`);
    }
    if (job.settings.md5Verify && !esploader.canVerifyWrittenFlashMd5()) {
      setStepState("verify-chip", "error");
      throw new Error("设备当前无法执行所选的硬件 MD5 校验，已在写入前停止。");
    }
    // Critical ESP32-S3 Native USB-JTAG fix: clear RTC_CNTL_OPTION1_REG (0x6000812C) bit 0
    // (RTC_CNTL_FORCE_DOWNLOAD_BOOT) IMMEDIATELY after entering the RAM stub!
    // Otherwise USB_UART_CHIP_RESET (RTS pulse) does not reset the RTC domain and the board
    // would reboot right back into ROM Download Mode instead of booting the aquarium!
    try {
      const ESP32S3_RTC_CNTL_OPTION1_REG = 0x6000812c;
      await esploader.writeReg(ESP32S3_RTC_CNTL_OPTION1_REG, 0x0, 0x00000001);
      clearedDownloadLatch = true;
      appendFlashLog("[芯片] 已清除 RTC 强制下载锁存位 (0x6000812C[0]=0)，确保复位后直接启动赛博鱼缸。");
    } catch (regErr) {
      appendFlashLog(`[芯片警告] 清除 0x6000812C 失败（若通过手动 BOOT+RST 进入则无影响）: ${regErr?.message || regErr}`);
    }
    setStepState("verify-chip", "done");

    // 5. Optional explicit full-chip erase (only in confirmed wipe mode!)
    currentStage = "write";
    setStepState("write", "active");
    if (job.settings.mode === "wipe") {
      setProgress(22, "正在清空设备原有数据，请勿拔线...");
      appendFlashLog("[擦除] 正在执行全片擦除 eraseFlash()，请耐心等待约 8~15 秒...");
      await esploader.eraseFlash();
      appendFlashLog("[擦除] 全片 Flash 擦除完成。");
    }

    // 6. Write flash with zlib compression + SparkMD5 hardware MD5 verification
    const writeStartPct = job.settings.mode === "wipe" ? 30 : 20;
    const writeSpanPct = 72 - (writeStartPct - 20); // up to 92%
    const partFractions = parts.map(() => 0);

    // Respect user's Hardware MD5 verification toggle genuinely in esptool-js 0.8.0
    if (!job.settings.md5Verify) {
      esploader.canVerifyWrittenFlashMd5 = () => false;
      appendFlashLog("[校验] 已按高级设置关闭硬件 Flash MD5 校验。");
    } else {
      appendFlashLog("[校验] 已启用 ESP_SPI_FLASH_MD5 硬件校验 (SparkMD5.hashBinary)。");
    }

    const writeOptions = {
      fileArray: parts.map((p) => ({
        address: p.address,
        data: p.data,
      })),
      flashSize: "keep",
      flashMode: "keep",
      flashFreq: "keep",
      eraseAll: false,
      compress: true,
      reportProgress(fileIndex, written, total) {
        const frac = total > 0 ? Math.min(1, written / total) : 1;
        partFractions[fileIndex] = frac;
        let weightedDone = 0;
        for (let i = 0; i < parts.length; i++) {
          weightedDone += parts[i].data.length * partFractions[i];
        }
        const overallFrac = totalUncompressed > 0 ? weightedDone / totalUncompressed : frac;
        const pct = writeStartPct + overallFrac * writeSpanPct;
        const cur = parts[fileIndex];
        setProgress(
          pct,
          `正在写入新固件 (${Math.round(overallFrac * 100)}%)，请勿拔线...`
        );
        if (frac >= 1 && job.settings.md5Verify) {
          currentStage = "md5";
          setStepState("md5", "active");
          setProgress(Math.min(95, pct), "正在校验固件完整性...");
        } else {
          currentStage = "write";
        }
      },
    };

    if (job.settings.md5Verify) {
      writeOptions.calculateMD5Hash = calculateFlashMd5;
    }

    await esploader.writeFlash(writeOptions);
    setStepState("write", "done");
    setStepState("md5", job.settings.md5Verify ? "done" : "skipped");
    currentStage = "reset";
    setStepState("reset", "active");
    setProgress(96, "写入完成，正在重启鱼缸...");
    resetAttempted = true;
    const resetSent = await hardResetSerialPort(port);

    // Release esptool transport before optional post-flash automatic RTC time sync
    let clockSyncRes = { synced: false, display: "" };
    if (resetSent) {
      try {
        if (transport) {
          await transport.disconnect();
          transport = null;
        } else if (port && (port.readable || port.writable)) {
          await port.close();
        }
      } catch (_) {
        transport = null;
        try {
          if (port && (port.readable || port.writable)) await port.close();
        } catch (_) {}
      }
      setProgress(98, "鱼缸重启中，正在自动同步时间...");
      try {
        clockSyncRes = await autoSyncTimeAfterFlash(port);
      } catch (syncErr) {
        appendFlashLog(`[校时] 自动同步时间跳过：${syncErr?.message || syncErr}`);
      }
    }
    setStepState("reset", resetSent ? "done" : "error");

    const elapsedSec = ((performance.now() - startedAt) / 1000).toFixed(1);
    const title = resetSent
      ? (clockSyncRes.synced ? "🎉 升级完成，时间已自动同步" : "🎉 升级完成，鱼缸正在重启")
      : "升级完成，请手动重启鱼缸";
    const verifyNote = job.settings.md5Verify ? "" : "（已按高级设置跳过完整性校验）";
    setProgress(100, `${title}（${elapsedSec} 秒）`);
    appendFlashLog(`[完成] ${title}，${job.settings.md5Verify ? "硬件 MD5 校验通过" : "已跳过硬件 MD5 校验"}。`);
    const safetyNote = job.settings.mode === "wipe"
      ? (clockSyncRes.synced
          ? `设备时间已同步为 ${clockSyncRes.display}，重启后请重新连接 Wi-Fi。`
          : "重启后请重新连接 Wi-Fi 并同步时间。")
      : (clockSyncRes.synced
          ? `设备时间已同步为 ${clockSyncRes.display}，拍立得相册与小鱼记录已完好保留。`
          : "拍立得相册与小鱼记录已完好保留。如时间未同步，可点击右侧按钮手动同步。");
    const next = resetSent ? "" : "请按一下设备侧面的重启键，或重新插拔电源即可启动。";
    showFlashResult(true, title, `${next}${safetyNote}${verifyNote}`, resetSent && !clockSyncRes.synced, "", !resetSent);
  } catch (err) {
    const translated = translateWebSerialError(err, {
      stage: currentStage,
      signalError,
      softBootSent,
      clearedDownloadLatch,
      deviceLost,
    });
    appendFlashLog(`[${translated.cancelled ? "取消" : "错误"}] ${translated.text}`);
    if (!translated.cancelled) {
      appendFlashLog(`[底层错误] ${err?.name || "Error"}: ${err?.message || err}`);
      if (lastSyncErr) {
        appendFlashLog(`[最后握手反馈] ${lastSyncErr}`);
      }
      if (signalError) {
        appendFlashLog(`[信号异常] ${signalError?.name || "Error"}: ${signalError?.message || signalError}`);
      }
    }
    if (translated.cancelled) {
      // User cancellation is NOT a hardware fault: clear active step indicator & show calm confirmation!
      setStepState("connect", "");
      setProgress(0, translated.text);
      showFlashResult(false, translated.title, translated.text, false, "", true);
    } else {
      const stageToStep = {
        "request-port": "connect",
        firmware: "connect",
        connect: "connect",
        "verify-chip": "verify-chip",
        write: "write",
        md5: "md5",
        reset: "reset",
      };
      const errStep = stageToStep[currentStage];
      if (errStep) setStepState(errStep, "error");
      const techLines = [translated.techDetail];
      if (lastSyncErr) techLines.push(`lastSyncErr: ${lastSyncErr}`);
      if (signalError) techLines.push(`signalError: ${signalError?.name || "Error"}: ${signalError?.message || signalError}`);
      showFlashResult(
        false,
        translated.title || "升级未能完成",
        translated.text,
        false,
        techLines.join("\n"),
        false,
        translated.quickTip || ""
      );
      setProgress(
        Number(el.progressBarWrap.getAttribute("aria-valuenow")) || 0,
        translated.suggestReplug
          ? "升级未完成，建议重新插拔 USB 数据线后重试"
          : "升级已中断，请检查提示后重试"
      );
    }
  } finally {
    // Always cleanly hard-reset once (if not already reset) and disconnect transport so port is NEVER left locked!
    try {
      if (!resetAttempted && port && (port.readable || port.writable)) {
        await hardResetSerialPort(port);
        resetAttempted = true;
      }
    } catch (_) {}
    try {
      if (transport) {
        await transport.disconnect();
      } else if (port && (port.readable || port.writable)) {
        await port.close();
      }
    } catch (_) {
      try {
        if (port && (port.readable || port.writable)) {
          await port.close();
        }
      } catch (_) {}
    }
    state.isFlashing = false;
    updateSerialButtons();
    updateActionUI();
  }
}

/* ==================== Built-in Web Serial Console (115200) ==================== */

function openSerialDrawer(scrollIntoView = false) {
  el.serialDrawer.classList.remove("hidden");
  el.btnToggleConsole.setAttribute("aria-expanded", "true");
  if (scrollIntoView) {
    el.serialDrawer.scrollIntoView({ behavior: "smooth", block: "nearest" });
  }
}

function closeSerialDrawer() {
  el.serialDrawer.classList.add("hidden");
  el.btnToggleConsole.setAttribute("aria-expanded", "false");
}

function showSerialToast(text, isError = false) {
  el.serialToast.textContent = text;
  el.serialToast.className = `serial-toast${isError ? " error" : ""}`;
  el.serialToast.classList.remove("hidden");
}

function updateSerialButtons() {
  const conn = state.serial.connected;
  if (el.consoleStatusDot) el.consoleStatusDot.classList.toggle("connected", conn);
  if (el.btnConsoleLive) el.btnConsoleLive.classList.toggle("hidden", !conn);
  el.btnSerialConnect.textContent = conn ? "⏏️ 断开串口" : "🔌 连接串口 (115200)";
  el.btnSerialConnect.className = conn ? "btn-tool peach" : "btn-tool mint";
  el.btnSerialConnect.disabled = !isWebSerialSupported() || state.isFlashing;
  el.btnQueryHealth.disabled = !conn || state.isFlashing;
  if (el.btnQueryFullHealth) el.btnQueryFullHealth.disabled = !conn || state.isFlashing;
  el.btnSyncClock.disabled = !conn || state.isFlashing;
  if (el.btnCalibrateImu) el.btnCalibrateImu.disabled = !conn || state.isFlashing;
  el.btnBenchFps.disabled = !conn || state.isFlashing;
}

function parseTelemetryLine(line) {
  let updated = false;
  // Parse V24+/V43+ Q-command JSON telemetry: aquarium status {"fw":"V43.9.4","fps":26.1,...}
  if (line.includes("aquarium status {")) {
    try {
      const jsonStr = line.slice(line.indexOf("{"));
      const st = JSON.parse(jsonStr);
      if (st.fw) { state.serial.metrics.fw = String(st.fw); updated = true; }
      if (typeof st.fps === "number") { state.serial.metrics.fps = `${st.fps.toFixed(1)} FPS`; updated = true; }
      if (typeof st.cpu === "number") { state.serial.metrics.cpu = `${st.cpu} MHz`; updated = true; }
      if (typeof st.heap === "number") { state.serial.metrics.heap = `${(st.heap / 1024).toFixed(1)} KB`; updated = true; }
      if (typeof st.pct === "number" || typeof st.vbat === "number") {
        state.serial.metrics.bat = `${st.pct ?? "--"}% (${typeof st.vbat === "number" ? `${st.vbat.toFixed(2)}V` : "--"})`;
        updated = true;
      }
      const verdict = compareFirmwareVersions(st.fw, state.manifest?.version);
      state.serial.versionVerdict = verdict.summary || null;
      const psramMb = typeof st.psram === "number" ? ` · PSRAM ${(st.psram / 1048576).toFixed(2)} MB` : "";
      const verdictSuffix = verdict.summary ? ` ｜ ${verdict.summary}` : "";
      showSerialToast(
        `🩺 体检正常：${st.fw || "--"} · ${typeof st.fps === "number" ? `${st.fps.toFixed(1)} FPS` : "--"} · 电量 ${st.pct ?? "--"}% · 陪伴 ${st.days ?? 0} 天 · ${st.fish ?? 0} 条鱼 · Heap ${typeof st.heap === "number" ? `${(st.heap / 1024).toFixed(1)} KB` : "--"}${psramMb}${verdictSuffix}`
      );
    } catch (_) {}
  }
  // Parse V43.9+ H-command full health JSON: aquarium health {"sys":{...},"fs":{...},"gallery":{...},"imu":{...}}
  if (line.includes("aquarium health {")) {
    try {
      const jsonStr = line.slice(line.indexOf("{"));
      const h = JSON.parse(jsonStr);
      state.serial.lastHealthJson = jsonStr;
      if (h.sys?.fw) { state.serial.metrics.fw = String(h.sys.fw); updated = true; }
      if (typeof h.perf?.fps_cur === "number") { state.serial.metrics.fps = `${h.perf.fps_cur.toFixed(1)} FPS`; updated = true; }
      if (typeof h.mem?.free_sram === "number") { state.serial.metrics.heap = `${(h.mem.free_sram / 1024).toFixed(1)} KB`; updated = true; }
      if (typeof h.power?.pct === "number" && h.power.pct >= 0) {
        const vb = typeof h.power.vbat === "number" ? `${h.power.vbat.toFixed(2)}V` : "--";
        state.serial.metrics.bat = `${h.power.pct}% (${vb})`;
        updated = true;
      }
      const verdict = compareFirmwareVersions(h.sys?.fw, state.manifest?.version);
      if (verdict.summary) state.serial.versionVerdict = verdict.summary;
      const fsTxt = h.fs?.state_zh || h.fs?.state || "未知";
      const galTxt = h.gallery ? `${h.gallery.valid ?? 0}张(坏${h.gallery.corrupt ?? 0}/待恢复${h.gallery.orphan ?? 0})` : "--";
      const imuTxt = h.imu?.state || "--";
      const nvsFails = h.nvs?.fails ?? 0;
      const wakeTxt = h.sleep?.policy_zh || h.sleep?.policy_code || "--";
      const hasAlert = (h.fs?.state && h.fs.state !== "READY") || (h.gallery?.corrupt > 0) ||
                       (h.imu?.state && h.imu.state !== "READY") || nvsFails > 0;
      showSerialToast(
        `🔬 完整健康：存储 ${fsTxt} · 相册 ${galTxt} · IMU ${imuTxt} · NVS失败 ${nvsFails} · 唤醒 ${wakeTxt}${verdict.summary ? ` ｜ ${verdict.summary}` : ""}`,
        hasAlert
      );
    } catch (_) {}
  }
  // Parse uptime_ms line: aquarium uptime_ms=... fps=20.42 render_avg_us=... heap=... vbat=4.18V pct=98
  if (line.includes("uptime_ms=")) {
    const fpsM = line.match(/\bfps=([0-9.]+)/);
    const rendM = line.match(/\brender_avg_us=([0-9]+)/);
    const heapM = line.match(/\bheap=([0-9]+)/);
    const vbatM = line.match(/\bvbat=([0-9.]+V)/);
    const pctM = line.match(/\bpct=(-?[0-9]+)/);
    if (fpsM) { state.serial.metrics.fps = `${fpsM[1]} FPS`; updated = true; }
    if (rendM) { state.serial.metrics.renderUs = `${(Number(rendM[1]) / 1000).toFixed(1)} ms`; updated = true; }
    if (heapM) { state.serial.metrics.heap = `${(Number(heapM[1]) / 1024).toFixed(1)} KB`; updated = true; }
    if (vbatM || pctM) {
      state.serial.metrics.bat = `${pctM ? `${pctM[1]}%` : "--"} (${vbatM ? vbatM[1] : "--"})`;
      updated = true;
    }
  }
  // Parse prof line: aquarium prof ... total=... cpu=240 heap=64976
  if (line.includes("aquarium prof")) {
    const totM = line.match(/\btotal=([0-9]+)/);
    const cpuM = line.match(/\bcpu=([0-9]+)/);
    const heapM = line.match(/\bheap=([0-9]+)/);
    if (totM) {
      const ms = Number(totM[1]) / 1000;
      state.serial.metrics.renderUs = `${ms.toFixed(1)} ms`;
      updated = true;
    }
    if (cpuM) { state.serial.metrics.cpu = `${cpuM[1]} MHz`; updated = true; }
    if (heapM) { state.serial.metrics.heap = `${(Number(heapM[1]) / 1024).toFixed(1)} KB`; updated = true; }
  }
  if (line.includes("rtc date synced") || line.includes("rtc synced")) {
    showSerialToast(`✅ 设备已确认校时成功：${line.trim()}`);
  }
  if (line.includes("imu recalibration ok")) {
    showSerialToast("⚖️ 水平与陀螺仪零偏已清零，请将鱼缸保持平稳静置约 1 秒完成重校准！");
  } else if (line.includes("imu recalibration failed") || line.includes("imu recalibration rejected")) {
    showSerialToast(`⚠️ 水平校准未生效：${line.trim()}`, true);
  }
  if (updated) {
    el.telemetryStrip.classList.remove("hidden");
    el.mFw.textContent = state.serial.metrics.fw || "--";
    el.mFps.textContent = state.serial.metrics.fps || "--";
    el.mRender.textContent = state.serial.metrics.renderUs || "--";
    el.mHeap.textContent = state.serial.metrics.heap || "--";
    el.mCpu.textContent = state.serial.metrics.cpu || "--";
    el.mBat.textContent = state.serial.metrics.bat || "--";
  }
}

function classifySerialLine(line, kind) {
  if (kind === "tx") return "hl-tx";
  if (kind === "err") return "hl-err";
  if (/aquarium\s+(prof|subfish|fish_us)\b/i.test(line)) return "hl-prof";
  if (/aquarium\s+stages\b/i.test(line)) return "hl-stages";
  if (/\buptime_ms=/.test(line) || /aquarium\s+(status|health)\s*\{/i.test(line)) return "hl-uptime";
  if (/\brtc(\s+date)?\s+synced\b/i.test(line) || /\bimu recalibration\b/i.test(line)) return "hl-rtc";
  return "";
}

function appendSerialLine(line, kind = "rx") {
  const placeholder = el.serialLogBox.querySelector(".log-placeholder");
  if (placeholder) placeholder.remove();

  const text = String(line);
  state.serial.lines.push(text);
  if (state.serial.lines.length > MAX_SERIAL_LOG_LINES) {
    state.serial.lines.shift();
    if (el.serialLogBox.firstChild) {
      el.serialLogBox.removeChild(el.serialLogBox.firstChild);
    }
  }

  const div = document.createElement("div");
  const cls = classifySerialLine(text, kind);
  div.className = cls ? `ser-line ${cls}` : "ser-line";
  div.textContent = text;
  el.serialLogBox.appendChild(div);
  el.serialLogBox.scrollTop = el.serialLogBox.scrollHeight;

  if (kind === "rx") {
    parseTelemetryLine(text);
  }
}

async function connectSerialConsole() {
  if (!isWebSerialSupported() || state.isFlashing) return;
  if (state.serial.connected) {
    await disconnectSerialConsole();
    return;
  }

  let stage = "request-port";
  try {
    const port = await navigator.serial.requestPort();
    stage = "connect";
    await port.open({ baudRate: 115200 });
    state.serial.port = port;
    state.serial.closing = false;
    state.serial.connected = true;
    state.serial.writer = port.writable.getWriter();
    state.serial.reader = port.readable.getReader();

    const info = port.getInfo ? port.getInfo() : {};
    const infoStr = info.usbVendorId && info.usbProductId
      ? `VID 0x${info.usbVendorId.toString(16)} / PID 0x${info.usbProductId.toString(16)}`
      : "Web Serial";
    appendSerialLine(`[已连接] 115200 bps (${infoStr})`, "tx");
    showSerialToast(`已连接串口 (${infoStr})，可点击「一键校时」或「一键测 FPS」。`);
    updateSerialButtons();

    const decoder = new TextDecoder();
    let lineBuf = "";
    state.serial.readLoopPromise = (async () => {
      try {
        while (!state.serial.closing) {
          const { value, done } = await state.serial.reader.read();
          if (done) break;
          if (!value) continue;
          lineBuf += decoder.decode(value, { stream: true });
          const parts = lineBuf.split(/\r?\n/);
          lineBuf = parts.pop() || "";
          for (const ln of parts) {
            if (ln.length > 0) appendSerialLine(ln, "rx");
          }
        }
        if (lineBuf.trim().length > 0) {
          appendSerialLine(lineBuf, "rx");
        }
      } catch (err) {
        if (!state.serial.closing) {
          appendSerialLine(`[串口断开] ${err.message || err}`, "err");
          showSerialToast("串口连接已断开（设备可能已拔出或复位）。", true);
        }
      } finally {
        if (!state.serial.closing) {
          await disconnectSerialConsole();
        }
      }
    })();
  } catch (err) {
    const translated = translateWebSerialError(err, { stage });
    if (translated.cancelled) {
      showSerialToast(translated.text, false);
    } else {
      showSerialToast(translated.text, true);
      appendSerialLine(`[连接失败] ${translated.text} (${translated.techDetail})`, "err");
    }
    await disconnectSerialConsole();
  }
}

async function disconnectSerialConsole(reason = "") {
  state.serial.closing = true;
  const { reader, writer, port, readLoopPromise } = state.serial;
  state.serial.reader = null;
  state.serial.writer = null;
  state.serial.port = null;
  state.serial.readLoopPromise = null;
  state.serial.connected = false;

  try {
    if (reader) {
      await reader.cancel().catch(() => {});
      reader.releaseLock();
    }
  } catch (_) {}
  try {
    if (readLoopPromise) {
      await Promise.race([readLoopPromise, sleep(250)]);
    }
  } catch (_) {}
  try {
    if (writer) {
      writer.releaseLock();
    }
  } catch (_) {}
  try {
    if (port && (port.readable || port.writable)) {
      await port.close();
    }
  } catch (_) {}

  if (reason) {
    appendSerialLine(`[串口] ${reason}`, "tx");
    showSerialToast(reason);
  }
  updateSerialButtons();
}

async function sendSerialText(payload, label) {
  if (!state.serial.connected || !state.serial.writer) {
    showSerialToast("请先点击「连接串口 (115200)」再发送指令。", true);
    return false;
  }
  // Safety guard: NEVER transmit 'P' which triggers 153KB binary AQUA_SHOT framebuffer dump!
  if (payload === "P" || payload.startsWith("P\n") || payload.startsWith("P\r")) {
    return false;
  }
  try {
    const encoded = new TextEncoder().encode(payload);
    await state.serial.writer.write(encoded);
    appendSerialLine(`[发送] ${label}`, "tx");
    return true;
  } catch (err) {
    showSerialToast(`发送失败：${err.message || err}`, true);
    return false;
  }
}

async function handleSyncClock() {
  const { cmd, display } = formatNowClockCommand();
  const ok = await sendSerialText(cmd, `${cmd.trim()} (电脑本地时间校时)`);
  if (ok) {
    showSerialToast(`🕒 已向赛博鱼缸发送校时指令：${display}（等待硬件 PCF85063A RTC 确认回显）`);
  }
}

async function handleQueryHealth() {
  const ok = await sendSerialText("Q\n", "Q (读取设备固件版本与实时体检)");
  if (ok) {
    showSerialToast("🩺 已发送体检查询指令 (Q)，等待设备回报版本、电量与内存状态...");
  }
}

async function handleQueryFullHealth() {
  const ok = await sendSerialText("H\n", "H (读取存储/相册/音频/IMU 完整健康诊断)");
  if (ok) {
    showSerialToast("🔬 已发送完整健康诊断指令 (H)，等待设备回报存储、相册、音频与 IMU 状态...");
  }
}

async function handleCalibrateImu() {
  const ok = await sendSerialText("Z\n", "Z (一键水平与陀螺仪零偏归零校准)");
  if (ok) {
    showSerialToast("⚖️ 已发送水平校准指令 (Z)，请将设备平稳放正约 1 秒...");
  }
}

async function handleBenchFps() {
  const ok = await sendSerialText("B", "B (请求单帧性能与 FPS 剖析)");
  if (ok) {
    showSerialToast("📊 已发送 'B' 测速指令，高亮显示 aquarium prof / stages / subfish / uptime_ms 遥测行。");
  }
}

async function copyTextToClipboard(text) {
  if (navigator.clipboard && navigator.clipboard.writeText) {
    await navigator.clipboard.writeText(text);
    return;
  }
  const ta = document.createElement("textarea");
  ta.value = text;
  ta.style.position = "fixed";
  ta.style.opacity = "0";
  document.body.appendChild(ta);
  ta.select();
  document.execCommand("copy");
  document.body.removeChild(ta);
}

/* ==================== Modals ==================== */

function openSettingsModal() {
  const radios = document.querySelectorAll('input[name="flashMode"]');
  for (const r of radios) {
    r.checked = r.value === state.settings.mode;
  }
  el.baudSelect.value = String(state.settings.baudrate);
  el.chkMd5Verify.checked = state.settings.md5Verify;
  el.settingsModal.classList.remove("hidden");
}

function closeSettingsModal() {
  el.settingsModal.classList.add("hidden");
}

function applySettingsFromModal() {
  if (state.isFlashing) return;
  const selectedRadio = document.querySelector('input[name="flashMode"]:checked');
  state.settings.mode = selectedRadio ? selectedRadio.value : "upgrade";
  state.settings.baudrate = Number(el.baudSelect.value) || 921600;
  state.settings.md5Verify = Boolean(el.chkMd5Verify.checked);
  closeSettingsModal();
  updateActionUI();
}

let pendingWipe = null;
function openWipeConfirmModal(job) {
  pendingWipe = job;
  el.wipeConfirmInput.value = "";
  el.btnProceedWipe.disabled = true;
  el.wipeConfirmModal.classList.remove("hidden");
  setTimeout(() => el.wipeConfirmInput.focus(), 30);
}

function closeWipeConfirmModal() {
  pendingWipe = null;
  el.btnProceedWipe.disabled = true;
  el.wipeConfirmModal.classList.add("hidden");
}

/* ==================== Bootstrap ==================== */

function bindElements() {
  const ids = [
    "btnToggleConsole", "btnConsoleLive", "consoleStatusDot", "btnOpenSettings", "btnThemeToggle", "themeIcon",
    "browserNoticeCard", "compatBanner", "compatIcon", "compatTitle", "compatDetail",
    "compatSteps", "compatActions", "btnCopyShareLink", "btnOpenGuide",
    "copyLinkFeedback", "manualCopyBox", "manualCopyInput", "guideSection", "helpTutorial",
    "tabOnline", "tabLocal", "btnBackOnline", "panelOnline", "panelLocal",
    "manifestLoading", "manifestLoaded", "manifestVersion", "manifestChip", "manifestBuiltAt",
    "manifestNotes", "manifestFileBadges", "btnRefreshManifest",
    "manifestError", "manifestErrorDetail", "btnRetryManifest", "btnSwitchToLocal",
    "dropZone", "localFileInput", "localFileInfo", "localBootAppBadge",
    "modeSummaryBar", "modeSummaryBadge", "baudSummaryBadge", "md5SummaryBadge", "dataSafetyBadge", "btnResetModeQuick",
    "btnFlash", "btnFlashLabel", "flashSubHint",
    "progressPanel", "stepTrack", "progressBarWrap", "progressBarFill",
    "progressStatusText", "progressPercentText", "flashResultBanner",
    "flashLogDetails", "flashLogOutput", "btnCopyFlashLog",
    "serialDrawer", "btnCloseConsole", "btnSerialConnect", "btnQueryHealth", "btnQueryFullHealth", "btnSyncClock",
    "btnCalibrateImu", "btnBenchFps", "btnCopyDiag", "btnClearSerial", "serialToast",
    "telemetryStrip", "mFw", "mFps", "mRender", "mHeap", "mCpu", "mBat", "serialLogBox",
    "settingsModal", "btnCloseSettings", "baudSelect", "chkMd5Verify",
    "btnResetSettings", "btnSaveSettings",
    "wipeConfirmModal", "btnCancelWipeTop", "btnCancelWipe", "wipeConfirmInput", "btnProceedWipe",
  ];
  for (const id of ids) {
    el[id] = $(id);
  }
}

function initEvents() {
  if (el.btnCopyShareLink) {
    el.btnCopyShareLink.addEventListener("click", () => {
      handleCopyShareLinkClick();
    });
  }
  if (el.btnOpenGuide) {
    el.btnOpenGuide.addEventListener("click", () => {
      scrollToFlasherGuide();
    });
  }
  if (el.manualCopyInput) {
    el.manualCopyInput.addEventListener("click", () => {
      try {
        el.manualCopyInput.select();
        el.manualCopyInput.setSelectionRange(0, el.manualCopyInput.value.length);
      } catch (_) {}
    });
  }

  el.tabOnline.addEventListener("click", () => {
    setSource("online");
    closeSettingsModal();
  });
  el.tabLocal.addEventListener("click", () => {
    setSource("local");
    closeSettingsModal();
  });
  if (el.btnBackOnline) {
    el.btnBackOnline.addEventListener("click", () => setSource("online"));
  }
  if (el.btnResetModeQuick) {
    el.btnResetModeQuick.addEventListener("click", () => {
      if (state.isFlashing) return;
      state.settings = { mode: "upgrade", baudrate: 921600, md5Verify: true };
      updateActionUI();
    });
  }

  el.btnRefreshManifest.addEventListener("click", () => fetchManifest());
  el.btnRetryManifest.addEventListener("click", () => fetchManifest());
  el.btnSwitchToLocal.addEventListener("click", () => setSource("local"));

  // Local drop zone & file picker
  el.dropZone.addEventListener("click", () => el.localFileInput.click());
  el.dropZone.addEventListener("keydown", (e) => {
    if (e.key === "Enter" || e.key === " ") {
      e.preventDefault();
      el.localFileInput.click();
    }
  });
  el.localFileInput.addEventListener("change", (e) => {
    const file = e.target.files?.[0];
    if (file) handleLocalFile(file);
  });
  for (const evName of ["dragenter", "dragover"]) {
    el.dropZone.addEventListener(evName, (e) => {
      e.preventDefault();
      el.dropZone.classList.add("drag-over");
    });
  }
  for (const evName of ["dragleave", "drop"]) {
    el.dropZone.addEventListener(evName, (e) => {
      e.preventDefault();
      el.dropZone.classList.remove("drag-over");
    });
  }
  el.dropZone.addEventListener("drop", (e) => {
    const file = e.dataTransfer?.files?.[0];
    if (file) handleLocalFile(file);
  });

  // Main Flash button (with secondary danger confirm gate in wipe mode!)
  el.btnFlash.addEventListener("click", () => {
    if (!isWebSerialSupported()) {
      updateBrowserCompatBanner();
      updateActionUI();
      return;
    }
    if (state.isFlashing || state.loadingInputs || pendingWipe) return;
    const job = snapshotFlashJob();
    if (job.settings.mode === "wipe") {
      openWipeConfirmModal(job);
    } else {
      runFlashPipeline(job);
    }
  });

  // Copy flash log
  el.btnCopyFlashLog.addEventListener("click", async (e) => {
    e.preventDefault();
    e.stopPropagation();
    const text = state.flashLogs.join("\n") || "(暂无烧录日志)";
    try {
      await copyTextToClipboard(text);
      el.btnCopyFlashLog.textContent = "✓ 已复制";
      setTimeout(() => { el.btnCopyFlashLog.textContent = "📋 复制日志"; }, 1600);
    } catch (_) {}
  });

  // Settings modal
  el.btnOpenSettings.addEventListener("click", openSettingsModal);
  el.btnCloseSettings.addEventListener("click", closeSettingsModal);
  el.btnSaveSettings.addEventListener("click", applySettingsFromModal);
  el.btnResetSettings.addEventListener("click", () => {
    if (state.isFlashing) return;
    state.settings = { mode: "upgrade", baudrate: 921600, md5Verify: true };
    openSettingsModal();
    updateActionUI();
  });
  el.settingsModal.addEventListener("click", (e) => {
    if (e.target === el.settingsModal) closeSettingsModal();
  });

  // Wipe confirmation modal
  el.btnCancelWipeTop.addEventListener("click", closeWipeConfirmModal);
  el.btnCancelWipe.addEventListener("click", closeWipeConfirmModal);
  el.wipeConfirmModal.addEventListener("click", (e) => {
    if (e.target === el.wipeConfirmModal) closeWipeConfirmModal();
  });
  el.wipeConfirmInput.addEventListener("input", () => {
    const v = el.wipeConfirmInput.value.trim().toUpperCase();
    el.btnProceedWipe.disabled = !(v === "清空重刷" || v === "ERASE");
  });
  el.btnProceedWipe.addEventListener("click", () => {
    const job = pendingWipe;
    const answer = el.wipeConfirmInput.value.trim().toUpperCase();
    if (!job || job.settings.mode !== "wipe" || !["清空重刷", "ERASE"].includes(answer)) return;
    closeWipeConfirmModal();
    runFlashPipeline(Object.freeze({ ...job, confirmed: true }));
  });

  // Escape closes open modals
  document.addEventListener("keydown", (e) => {
    if (e.key !== "Escape") return;
    if (!el.wipeConfirmModal.classList.contains("hidden")) {
      closeWipeConfirmModal();
    } else if (!el.settingsModal.classList.contains("hidden")) {
      closeSettingsModal();
    }
  });

  // Web Serial Console Drawer (opened from Advanced Tools modal or live status pill)
  el.btnToggleConsole.addEventListener("click", () => {
    closeSettingsModal();
    if (el.serialDrawer.classList.contains("hidden")) {
      openSerialDrawer(true);
    } else {
      closeSerialDrawer();
    }
  });
  if (el.btnConsoleLive) {
    el.btnConsoleLive.addEventListener("click", () => {
      if (el.serialDrawer.classList.contains("hidden")) {
        openSerialDrawer(true);
      } else {
        closeSerialDrawer();
      }
    });
  }
  el.btnCloseConsole.addEventListener("click", closeSerialDrawer);
  el.btnSerialConnect.addEventListener("click", connectSerialConsole);
  el.btnQueryHealth.addEventListener("click", handleQueryHealth);
  if (el.btnQueryFullHealth) el.btnQueryFullHealth.addEventListener("click", handleQueryFullHealth);
  el.btnSyncClock.addEventListener("click", handleSyncClock);
  if (el.btnCalibrateImu) el.btnCalibrateImu.addEventListener("click", handleCalibrateImu);
  el.btnBenchFps.addEventListener("click", handleBenchFps);
  el.btnClearSerial.addEventListener("click", () => {
    state.serial.lines = [];
    el.serialLogBox.textContent = "";
    const ph = document.createElement("div");
    ph.className = "log-placeholder";
    ph.textContent = "日志已清空。";
    el.serialLogBox.appendChild(ph);
  });
  el.btnCopyDiag.addEventListener("click", async () => {
    const m = state.serial.metrics;
    const report = [
      "=== 赛博鱼缸 诊断报告 ===",
      `时间: ${new Date().toISOString()}`,
      `在线固件版本: ${state.manifest?.version || "N/A"} · 设备当前固件: ${m.fw || "--"}${state.serial.versionVerdict ? ` (${state.serial.versionVerdict})` : ""}`,
      `指标: FPS=${m.fps || "--"}, 单帧=${m.renderUs || "--"}, Heap=${m.heap || "--"}, CPU=${m.cpu || "--"}, 电源=${m.bat || "--"}`,
      `浏览器: ${navigator.userAgent}`,
      ...(state.serial.lastHealthJson ? [`--- 完整健康快照 (H) ---`, state.serial.lastHealthJson] : []),
      "--- 串口日志 ---",
      ...state.serial.lines.slice(-120),
    ].join("\n");
    try {
      await copyTextToClipboard(report);
      showSerialToast("📋 诊断报告已复制到剪贴板，可直接粘贴发给作者排查！");
    } catch (err) {
      showSerialToast(`复制失败：${err.message || err}`, true);
    }
  });
}

let appInitialized = false;

function init() {
  if (appInitialized) return;
  appInitialized = true;
  bindElements();
  initTheme();
  updateBrowserCompatBanner();
  initEvents();
  updateActionUI();
  updateSerialButtons();
  fetchManifest({ autoFallbackToLocal: true });
}

if (typeof document !== "undefined") {
  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", init);
  } else {
    init();
  }
}
