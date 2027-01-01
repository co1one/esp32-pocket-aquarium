/* ============================================================================
 * Pocket Crayon Aquarium — Web Flasher Browser Compatibility & Error Module
 * Pure ES module shared by docs/app.js and automated Node.js / browser tests.
 * - Capability detection is ALWAYS the final source of truth (no brand whitelist).
 * - Never calls navigator.serial.requestPort() or touches clipboard automatically.
 * ============================================================================ */

const SAFE_SHARE_QUERY_KEYS = new Set([
  "device",
  "model",
  "board",
  "version",
  "ver",
  "fw",
  "channel",
  "mode",
  "theme",
  "lang",
]);

function checkPermissionsPolicyBlocksSerial(env) {
  const doc = env && env.document;
  if (!doc) return false;
  try {
    if (doc.permissionsPolicy && typeof doc.permissionsPolicy.allowsFeature === "function") {
      if (doc.permissionsPolicy.allowsFeature("serial") === false) return true;
    }
  } catch (_) {}
  try {
    if (doc.featurePolicy && typeof doc.featurePolicy.allowsFeature === "function") {
      if (doc.featurePolicy.allowsFeature("serial") === false) return true;
    }
  } catch (_) {}
  return false;
}

function isLocalhostHost(hostname) {
  const h = String(hostname || "").toLowerCase();
  return h === "localhost" || h === "127.0.0.1" || h === "[::1]" || h.endsWith(".localhost");
}

function resolveSecureContext(env) {
  if (env && typeof env.isSecureContext === "boolean") {
    return env.isSecureContext;
  }
  const loc = env && env.location;
  if (!loc) return false;
  const proto = String(loc.protocol || "").toLowerCase();
  return proto === "https:" || isLocalhostHost(loc.hostname);
}

/**
 * Real capability detection + environment classification (States A..F + Permissions Policy).
 * @param {object} [env] Browser-like global object (defaults to globalThis).
 */
export function detectFlasherEnvironment(env = globalThis) {
  const nav = (env && env.navigator) || {};
  const ua = String(nav.userAgent || "");
  const isWeChat = /MicroMessenger/i.test(ua);
  const isQQ = /\bQQ\/|\bQQBrowser\b|MQQBrowser/i.test(ua);
  const isMobileOrTablet =
    /Android|iPhone|iPad|iPod|Mobile|Tablet|HarmonyOS/i.test(ua) ||
    Boolean(nav.userAgentData && nav.userAgentData.mobile);

  const isSecureContext = resolveSecureContext(env);
  const serialObj = nav.serial;
  const hasSerialApi = Boolean(serialObj && typeof serialObj.requestPort === "function");
  const policyBlockedSerial = checkPermissionsPolicyBlocksSerial(env);
  const canFlash = Boolean(isSecureContext && hasSerialApi && !policyBlockedSerial);

  const isChromeOrEdge =
    (/\bEdg(A|iOS)?\//i.test(ua) || /\bChrome\//i.test(ua)) &&
    !isWeChat &&
    !isQQ &&
    !/\bOPR\/|\bOpera\b|\bFirefox\//i.test(ua);

  // State A / State F: Actually supports Web Serial (NO brand whitelist; mobile with Web Serial also allowed!).
  if (canFlash) {
    return {
      state: isChromeOrEdge ? "supported" : "supported_other",
      canFlash: true,
      isSecureContext,
      hasSerialApi,
      policyBlockedSerial,
      isWeChat,
      isQQ,
      isMobileOrTablet,
      severity: "ok",
      title: "✓ 当前浏览器支持网页烧录",
      detail: "请使用支持数据传输的 USB 数据线连接设备，然后点击下方烧录按钮。",
      steps: [],
      showCopyLink: false,
      showTutorialBtn: false,
      ctaDisabledLabel: "",
    };
  }

  // State D: Insecure context (HTTP non-localhost, file://, etc.)
  if (!isSecureContext) {
    return {
      state: "insecure_context",
      canFlash: false,
      isSecureContext,
      hasSerialApi,
      policyBlockedSerial,
      isWeChat,
      isQQ,
      isMobileOrTablet,
      severity: "danger",
      title: "当前页面连接不满足网页烧录的安全要求",
      detail: "请通过官方 HTTPS 地址重新打开本页面，不要关闭浏览器安全保护。",
      steps: [],
      showCopyLink: true,
      showTutorialBtn: true,
      ctaDisabledLabel: "当前为非安全连接，无法启动烧录",
    };
  }

  // Permissions Policy explicitly disables Web Serial (e.g. embedded iframe without allow="serial")
  if (policyBlockedSerial) {
    return {
      state: "policy_blocked",
      canFlash: false,
      isSecureContext,
      hasSerialApi,
      policyBlockedSerial,
      isWeChat,
      isQQ,
      isMobileOrTablet,
      severity: "danger",
      title: "浏览器安全策略限制了串口访问",
      detail: "浏览器未允许本页面访问串口（Permissions Policy 禁用 serial），请检查网站权限或在独立浏览器标签页中重新打开本页。",
      steps: [],
      showCopyLink: true,
      showTutorialBtn: true,
      ctaDisabledLabel: "当前页面串口权限受限，无法烧录",
    };
  }

  // State B: WeChat built-in browser (Android / iOS / Desktop WeChat without Web Serial)
  if (isWeChat) {
    return {
      state: "wechat",
      canFlash: false,
      isSecureContext,
      hasSerialApi,
      policyBlockedSerial,
      isWeChat,
      isQQ,
      isMobileOrTablet,
      severity: "wechat",
      title: "⚠️ 当前正在使用微信内置浏览器",
      detail: "微信内置浏览器无法直接进行网页烧录。请优先将链接发送到电脑，使用电脑端 Chrome 或 Edge 完成烧录（切到手机普通浏览器通常仍无法连接 USB 串口）。",
      steps: [
        "点击右上角「···」。",
        "选择「在浏览器中打开」或直接点击下方按钮复制当前链接。",
        "建议将链接发送到电脑（如微信文件传输助手）。",
        "使用电脑上的 Google Chrome 或 Microsoft Edge 浏览器打开。",
        "通过支持数据传输的 USB 数据线连接赛博鱼缸，开始烧录。",
      ],
      showCopyLink: true,
      showTutorialBtn: true,
      ctaDisabledLabel: "微信内置浏览器暂不支持直接烧录",
    };
  }

  // State E: Mobile / Tablet browser without Web Serial
  if (isMobileOrTablet) {
    return {
      state: "mobile_unsupported",
      canFlash: false,
      isSecureContext,
      hasSerialApi,
      policyBlockedSerial,
      isWeChat,
      isQQ,
      isMobileOrTablet,
      severity: "warn",
      title: "当前设备或浏览器不支持直接网页烧录",
      detail: "建议将链接复制到电脑，使用电脑上的 Google Chrome 或 Microsoft Edge 浏览器，并通过支持数据传输的 USB 数据线连接赛博鱼缸。",
      steps: [],
      showCopyLink: true,
      showTutorialBtn: true,
      ctaDisabledLabel: "当前移动设备暂不支持网页烧录",
    };
  }

  // State C: Desktop browser without Web Serial (Safari, Firefox, QQ built-in without serial, etc.)
  const qqPrefix = isQQ ? "QQ 内置浏览器通常不支持网页串口烧录。" : "";
  return {
    state: "unsupported",
    canFlash: false,
    isSecureContext,
    hasSerialApi,
    policyBlockedSerial,
    isWeChat,
    isQQ,
    isMobileOrTablet,
    severity: "warn",
    title: "当前浏览器不支持网页烧录",
    detail: `${qqPrefix}请复制本页链接，使用电脑上的 Google Chrome 或 Microsoft Edge 浏览器打开。`,
    steps: [],
    showCopyLink: true,
    showTutorialBtn: true,
    ctaDisabledLabel: "当前浏览器不支持网页串口，无法烧录",
  };
}

/**
 * Builds a clean, canonical shareable URL for copying:
 * - Preserves allowlisted non-sensitive parameters (device, model, version, theme, etc.)
 * - Strips temporary credentials, tokens, session IDs, and WeChat/QQ tracking params.
 * @param {object} [locationLike] window.location-like object
 * @param {string} [canonicalHref] optional <link rel="canonical"> href
 */
export function buildCanonicalShareUrl(locationLike, canonicalHref = "") {
  const rawHref = String((locationLike && locationLike.href) || "").trim();
  const baseCandidate = String(canonicalHref || "").trim();
  let parsed = null;
  let currentParsed = null;

  try {
    if (rawHref) currentParsed = new URL(rawHref);
  } catch (_) {}

  try {
    if (baseCandidate) {
      const cand = currentParsed ? new URL(baseCandidate, currentParsed.href) : new URL(baseCandidate);
      if (cand.protocol === "https:" || cand.protocol === "http:") {
        // Use canonical URL when on production origin (or when no current URL); keep local dev origin on localhost!
        if (!currentParsed || !isLocalhostHost(currentParsed.hostname)) {
          parsed = cand;
        }
      }
    }
  } catch (_) {}

  if (!parsed) {
    parsed = currentParsed;
  }
  if (!parsed) {
    return baseCandidate || rawHref || "";
  }

  const out = new URL(parsed.origin + parsed.pathname);
  if (currentParsed) {
    for (const [k, v] of currentParsed.searchParams.entries()) {
      const kl = k.toLowerCase();
      if (SAFE_SHARE_QUERY_KEYS.has(kl) && v.length <= 64) {
        out.searchParams.set(kl, v);
      }
    }
  }
  return out.toString();
}

/**
 * User-initiated copy helper with honest failure reporting & manual-copy fallback signal.
 * NEVER fabricates success when Clipboard API is unavailable or denied.
 * @param {string} url
 * @param {object} [env]
 */
export async function copyFlasherLink(url, env = globalThis) {
  const targetUrl = String(url || "").trim();
  if (!targetUrl) {
    return {
      ok: false,
      method: "manual",
      url: "",
      message: "未能获取当前页面链接，请直接从浏览器地址栏复制。",
    };
  }
  const clip = env && env.navigator && env.navigator.clipboard;
  if (clip && typeof clip.writeText === "function") {
    try {
      await clip.writeText(targetUrl);
      return {
        ok: true,
        method: "clipboard",
        url: targetUrl,
        message: "链接已复制，请在电脑端 Chrome 或 Edge 浏览器中打开。",
      };
    } catch (_) {
      return {
        ok: false,
        method: "manual",
        url: targetUrl,
        message: "剪贴板权限受限，请长按或全选下方链接手动复制，然后在电脑端 Chrome 或 Edge 中打开。",
      };
    }
  }
  return {
    ok: false,
    method: "manual",
    url: targetUrl,
    message: "当前环境不支持一键自动复制，请长按或全选下方链接手动复制，然后在电脑端 Chrome 或 Edge 中打开。",
  };
}

/**
 * Classifies Web Serial / esptool-js / firmware-fetch errors into clear Chinese user guidance
 * plus raw technical detail for optional developer inspection.
 * @param {any} err
 * @param {object} [ctx] { stage, canFlash, signalError, softBootSent, clearedDownloadLatch }
 */
export function classifyFlashError(err, ctx = {}) {
  const name = String((err && err.name) || "Error");
  const msg = String((err && err.message) || err || "未知错误");
  const stage = String(ctx.stage || "");
  const techDetail = `${name}: ${msg}${stage ? ` (stage=${stage})` : ""}`;

  // 1. Browser unsupported
  if (ctx.canFlash === false || /web serial.*not supported|navigator\.serial/i.test(msg)) {
    return {
      category: "unsupported",
      cancelled: false,
      suggestReplug: false,
      quickTip: "",
      title: "当前浏览器不支持网页烧录",
      text: "当前浏览器不支持网页烧录，请使用电脑端 Chrome 或 Edge 浏览器。",
      techDetail,
    };
  }

  // 6. Device disconnected during flashing / active transfer
  if (
    ctx.deviceLost ||
    /device.*lost|has been lost|disconnected|device removed|breakerror|framingerror|the device has been lost/i.test(msg) ||
    (stage === "write" && (name === "NotFoundError" || name === "NetworkError" || /stream.*closed|writable.*closed|abort/i.test(msg)))
  ) {
    return {
      category: "disconnected",
      cancelled: false,
      suggestReplug: true,
      quickTip: "🔌 建议先试：拔掉 USB 数据线，等 2 秒重新插紧（优先插电脑自带 USB 口），再点上方按钮重试。",
      title: "烧录过程中设备断开",
      text: "设备连接已断开，请重新插紧 USB 数据线后再试。",
      techDetail,
    };
  }

  // 2. User cancelled port picker (NOT a hardware error; never auto-retry!)
  if (
    stage === "request-port" && (name === "NotFoundError" || name === "AbortError" ||
    /no port selected by the user/i.test(msg))
  ) {
    return {
      category: "cancelled",
      cancelled: true,
      suggestReplug: false,
      quickTip: "",
      title: "已取消选择设备",
      text: "已取消选择设备，您可以重新点击烧录按钮。",
      techDetail,
    };
  }

  // 3. Browser permission or Permissions Policy restriction
  if (
    name === "SecurityError" ||
    name === "NotAllowedError" ||
    /permissions policy|feature policy|disallowed by permissions|access to serial.*denied/i.test(msg)
  ) {
    return {
      category: "permission",
      cancelled: false,
      suggestReplug: false,
      quickTip: "",
      title: "浏览器限制了串口权限",
      text: "浏览器未允许本页面访问串口，请检查网站权限或使用支持网页烧录的浏览器重新打开。",
      techDetail,
    };
  }

  // 4. Unsupported or unrecognized chip model
  if (
    /安全拦截|并非\s*ESP32-S3|而非\s*ESP32-S3|目标芯片不匹配|unsupported chip|unknown chip|chip.*mismatch/i.test(msg)
  ) {
    return {
      category: "unsupported_device",
      cancelled: false,
      suggestReplug: false,
      quickTip: "",
      title: "无法确认目标设备型号",
      text: "无法确认目标设备型号，请检查设备型号及固件版本。为保护设备安全，本次未写入任何数据。",
      techDetail,
    };
  }

  // 4b. Hardware Flash MD5 verification unsupported or mismatch
  if (
    /无法执行所选的硬件\s*MD5|md5.*mismatch|flash\s*md5|hash\s+of\s+data\s+mismatch|硬件\s*MD5\s*校验/i.test(msg)
  ) {
    const unsupportedMd5 = /无法执行所选的硬件\s*MD5/i.test(msg);
    return {
      category: "verify_failed",
      cancelled: false,
      suggestReplug: !unsupportedMd5,
      quickTip: unsupportedMd5
        ? ""
        : "🔌 建议先试：拔掉 USB 数据线重新插上（或换一根更短的数据线），再点上方按钮重试。",
      title: "硬件 MD5 校验未通过",
      text: unsupportedMd5
        ? "设备当前无法执行所选的硬件 MD5 校验，已在写入前安全停止，未修改闪存数据。"
        : "写入后的硬件 Flash MD5 校验未通过，请重新插拔或更换更短的 USB-C 数据线后重试。",
      techDetail,
    };
  }

  // 5a. Firmware binary integrity / local validation failure (distinct from network fetch failure)
  const isNetworkFetchError =
    /failed to fetch|networkerror when attempting to fetch|无法下载|下载失败|固件清单|HTTP\s*[45]\d\d/i.test(msg);
  const isBinaryIntegrityError =
    /SHA-256|校验失败|校验未通过|魔数|段头|段长度|段校验|应用描述符|长度异常|长度不符|分区表头|芯片头|分区清单不一致|请先拖入|文件为空|体积.*超过|体积.*偏小/i.test(msg);
  if (!isNetworkFetchError && isBinaryIntegrityError) {
    return {
      category: "firmware_invalid",
      cancelled: false,
      suggestReplug: false,
      quickTip: "",
      title: "固件文件校验未通过",
      text: "固件文件损坏、结构不完整或摘要校验未通过，请重新下载或重新选择有效的 ESP32-S3 固件文件。",
      techDetail,
    };
  }

  // 5b. Firmware fetch / network load failure
  if (
    stage === "firmware" ||
    isNetworkFetchError
  ) {
    return {
      category: "firmware_load",
      cancelled: false,
      suggestReplug: false,
      quickTip: "",
      title: "固件文件加载失败",
      text: "固件加载失败，请检查网络连接后重试。",
      techDetail,
    };
  }

  // 7. Serial port occupied by another program
  if (
    name === "NetworkError" ||
    name === "InvalidStateError" ||
    /failed to open serial port|already open|port is already|busy|in use|access denied|resource busy/i.test(msg)
  ) {
    return {
      category: "port_busy",
      cancelled: false,
      suggestReplug: true,
      quickTip: "🔌 建议先试：关闭其他可能连着鱼缸的网页或软件；如果找不到占用程序，拔掉 USB 数据线等 2 秒重新插上通常也能恢复。",
      title: "串口可能被其他程序占用",
      text: "设备串口可能被其他程序占用，请关闭串口助手、Arduino 串口监视器或其他烧录网页后重试。",
      techDetail,
    };
  }

  // 8. Cannot establish connection / handshake / DTR-RTS signal failure
  if (
    /setSignals|control signals/i.test(msg) ||
    ctx.signalError ||
    /timed out|failed to connect|no serial data|serial data stream stopped|invalid head/i.test(msg)
  ) {
    const extra =
      ctx.softBootSent && !ctx.clearedDownloadLatch
        ? "设备可能已进入黑屏下载模式，可直接再次点击升级，或拔掉 USB 数据线重新插上后重试。"
        : "若重新插拔后仍多次失败，可展开下方「升级失败或无法开机怎么办」按步骤进入恢复模式。";
    return {
      category: "connect_failed",
      cancelled: false,
      suggestReplug: true,
      quickTip: "🔌 建议先试：拔掉 USB 数据线，等 2 秒重新插上，再点上方按钮重试（大多数连接失败重新插拔一次即可成功）。",
      title: "无法建立设备连接",
      text: `请确认使用的是支持数据传输的 USB 数据线。${extra}`,
      techDetail,
    };
  }

  // Fallback
  return {
    category: "unknown",
    cancelled: false,
    suggestReplug: true,
    quickTip: "🔌 建议先试：拔掉 USB 数据线，等 2 秒重新插上，再点上方按钮重试一次。",
    title: "烧录未能完成",
    text: "烧录过程中遇到异常，多数情况下重新插拔 USB 数据线后再试即可恢复，也可展开下方技术详情排查。",
    techDetail,
  };
}

function parseVersionParts(raw) {
  const s = String(raw || "").trim();
  const m = s.match(/^[vV]?(\d+(?:\.\d+)*)/);
  if (!m) return null;
  return m[1].split(".").map((n) => Number.parseInt(n, 10));
}

/**
 * Compares device firmware version (from serial Q/H telemetry) against latest manifest version.
 * Uses numeric dotted-segment comparison so V43.10 > V43.9.4.
 */
export function compareFirmwareVersions(deviceFw, latestFw) {
  const deviceLabel = String(deviceFw || "").trim();
  const latestLabel = String(latestFw || "").trim();
  const dParts = parseVersionParts(deviceLabel);
  const lParts = parseVersionParts(latestLabel);
  if (!dParts || !lParts) {
    return {
      status: "unknown",
      cmp: null,
      deviceLabel: deviceLabel || "--",
      latestLabel: latestLabel || "--",
      summary: "",
    };
  }
  const len = Math.max(dParts.length, lParts.length);
  let cmp = 0;
  for (let i = 0; i < len; ++i) {
    const a = dParts[i] || 0;
    const b = lParts[i] || 0;
    if (a !== b) {
      cmp = a < b ? -1 : 1;
      break;
    }
  }
  if (cmp === 0) {
    return {
      status: "latest",
      cmp: 0,
      deviceLabel,
      latestLabel,
      summary: `✅ 已是最新固件 (${deviceLabel})，无需重刷`,
    };
  }
  if (cmp < 0) {
    return {
      status: "update_available",
      cmp: -1,
      deviceLabel,
      latestLabel,
      summary: `🆕 检测到新版本 ${latestLabel}（当前 ${deviceLabel}），可点上方一键无损升级`,
    };
  }
  return {
    status: "device_newer",
    cmp: 1,
    deviceLabel,
    latestLabel,
    summary: `🧪 设备版本 (${deviceLabel}) 高于在线清单 (${latestLabel})`,
  };
}
