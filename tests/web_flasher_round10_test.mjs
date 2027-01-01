import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { compareFirmwareVersions } from "../docs/compat.mjs";

const base = new URL("../docs/", import.meta.url);
const read = (name) => readFileSync(new URL(name, base), "utf8");

// 1. Numeric firmware version comparison (V43.10 > V43.9.4 > V43.9.3 > V43.8)
{
  const up = compareFirmwareVersions("V43.8", "V43.9.4");
  assert.equal(up.status, "update_available");
  assert.equal(up.cmp, -1);
  assert.match(up.summary, /新版本/);

  const same = compareFirmwareVersions("v43.9.4", "V43.9.4");
  assert.equal(same.status, "latest");
  assert.equal(same.cmp, 0);
  assert.match(same.summary, /已是最新/);

  const newer = compareFirmwareVersions("V43.10", "V43.9.4");
  assert.equal(newer.status, "device_newer");
  assert.equal(newer.cmp, 1);

  const unk = compareFirmwareVersions("", "V43.9.4");
  assert.equal(unk.status, "unknown");
  assert.equal(unk.cmp, null);
}

// 2. HTML buttons & app.js telemetry/H/Z handlers
{
  const html = read("index.html");
  assert.match(html, /id="btnQueryFullHealth"/);
  assert.match(html, /id="btnCalibrateImu"/);

  const src =
    read("app.js").replaceAll('from "./', 'from "' + base.href) +
    "\nexport { state, el, parseTelemetryLine, classifySerialLine, handleQueryFullHealth, handleCalibrateImu, updateSerialButtons };";
  const api = await import("data:text/javascript;base64," + Buffer.from(src).toString("base64"));

  const makeEl = () => ({
    textContent: "",
    className: "",
    disabled: false,
    scrollTop: 0,
    scrollHeight: 0,
    appendChild() {},
    querySelector() { return null; },
    classList: { add() {}, remove() {}, toggle() {} },
  });
  globalThis.document = { createElement: makeEl, querySelectorAll: () => [] };
  for (const m of html.matchAll(/id="([^"]+)"/g)) api.el[m[1]] = makeEl();

  api.state.manifest = { version: "V43.9.4" };
  api.state.env = { canFlash: true };

  // Q-command telemetry -> compares version and surfaces update prompt!
  api.parseTelemetryLine('aquarium status {"fw":"V43.8","fps":28.5,"cpu":240,"vbat":4.10,"pct":92,"days":5,"fish":12,"heap":98304,"psram":6291456}');
  assert.equal(api.state.serial.metrics.fw, "V43.8");
  assert.match(api.el.serialToast.textContent, /检测到新版本 V43\.9\.4/);
  assert.match(api.state.serial.versionVerdict, /新版本/);

  // Q-command on matching version -> reports latest!
  api.parseTelemetryLine('aquarium status {"fw":"V43.9.4","fps":29.0,"cpu":240,"vbat":4.15,"pct":96,"days":5,"fish":12,"heap":98304}');
  assert.match(api.el.serialToast.textContent, /已是最新固件/);

  // H-command full health JSON -> caches snapshot & formats Chinese health summary (and highlights alerts)!
  const okHealth = JSON.stringify({
    sys: { fw: "V43.9.4", uptime_s: 120, reset: "POWERON" },
    perf: { fps_cur: 29.2 },
    mem: { free_sram: 90112 },
    fs: { state: "READY", state_zh: "正常" },
    gallery: { valid: 4, corrupt: 0, orphan: 0 },
    nvs: { fails: 0 },
    power: { vbat: 4.12, pct: 95 },
    sleep: { policy_zh: "均衡模式" },
    imu: { state: "READY" },
  });
  api.parseTelemetryLine(`aquarium health ${okHealth}`);
  assert.equal(api.state.serial.lastHealthJson, okHealth);
  assert.match(api.el.serialToast.textContent, /存储 正常/);
  assert.equal(api.el.serialToast.className, "serial-toast");
  assert.equal(api.classifySerialLine(`aquarium health ${okHealth}`, "rx"), "hl-uptime");

  const warnHealth = JSON.stringify({
    sys: { fw: "V43.9.4" },
    fs: { state: "MOUNT_FAIL", state_zh: "挂载失败" },
    gallery: { valid: 0, corrupt: 1, orphan: 1 },
    nvs: { fails: 2 },
    sleep: { policy_zh: "极致省电" },
    imu: { state: "UNAVAILABLE" },
  });
  api.parseTelemetryLine(`aquarium health ${warnHealth}`);
  assert.equal(api.el.serialToast.className, "serial-toast error");

  // Z-command recalibration echo -> toast feedback + highlight!
  api.parseTelemetryLine("imu recalibration ok: neutral & gyro bias cleared (prev_gyro=TRUSTED; hold still ~1s)");
  assert.match(api.el.serialToast.textContent, /水平与陀螺仪零偏已清零/);
  assert.equal(api.el.serialToast.className, "serial-toast");
  assert.equal(api.classifySerialLine("imu recalibration ok", "rx"), "hl-rtc");

  api.parseTelemetryLine("imu recalibration failed: IMU unavailable");
  assert.equal(api.el.serialToast.className, "serial-toast error");

  // Serial TX commands for H and Z
  const sent = [];
  api.state.serial.connected = true;
  api.state.serial.writer = {
    async write(buf) { sent.push(new TextDecoder().decode(buf)); },
  };
  api.updateSerialButtons();
  assert.equal(api.el.btnQueryFullHealth.disabled, false);
  assert.equal(api.el.btnCalibrateImu.disabled, false);
  await api.handleQueryFullHealth();
  await api.handleCalibrateImu();
  assert.deepEqual(sent, ["H\n", "Z\n"]);
}

console.log("PASS round 10 web version comparison, H full health parser, and Z IMU calibration controls");
