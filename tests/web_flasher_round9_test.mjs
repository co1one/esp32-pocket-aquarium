import assert from "node:assert/strict";
import { webcrypto } from "node:crypto";
import { readFileSync } from "node:fs";
import { classifyFlashError } from "../docs/compat.mjs";

globalThis.crypto ??= webcrypto;

const base = new URL("../docs/", import.meta.url);
const read = (name) => readFileSync(new URL(name, base));
const src =
  read("app.js").toString().replaceAll('from "./', 'from "' + base.href) +
  "\nexport { state, el, fetchPartBinary, preloadBundledBootApp0, setStepState, runFlashPipeline, snapshotFlashJob };";
const api = await import("data:text/javascript;base64," + Buffer.from(src).toString("base64"));

// 1. Error classification accuracy: chip mismatch ("而非 ESP32-S3"), hardware MD5 verify, binary integrity vs network.
{
  const chipBinErr = new Error("目标芯片不匹配！该固件头标记为 ESP32-C3 (chip_id=5)，而非 ESP32-S3 (chip_id=9)，已拦截防止变砖。");
  const c1 = classifyFlashError(chipBinErr, { stage: "firmware", canFlash: true });
  assert.equal(c1.category, "unsupported_device");

  const md5Unsupported = new Error("设备当前无法执行所选的硬件 MD5 校验，已在写入前停止。");
  const c2 = classifyFlashError(md5Unsupported, { stage: "verify-chip", canFlash: true });
  assert.equal(c2.category, "verify_failed");
  assert.match(c2.text, /硬件 MD5 校验/);

  const md5Mismatch = new Error("Flash MD5 mismatch on partition app0");
  const c3 = classifyFlashError(md5Mismatch, { stage: "md5", canFlash: true });
  assert.equal(c3.category, "verify_failed");

  const shaMismatch = new Error("固件 SHA-256 摘要不匹配，请重新下载。");
  const c4 = classifyFlashError(shaMismatch, { stage: "firmware", canFlash: true });
  assert.equal(c4.category, "firmware_invalid");
  assert.doesNotMatch(c4.text, /检查网络连接/);

  const netErr = new Error("无法下载 aquarium.ino.bin: HTTP 404");
  const c5 = classifyFlashError(netErr, { stage: "firmware", canFlash: true });
  assert.equal(c5.category, "firmware_load");
  assert.match(c5.text, /检查网络连接/);
}

// 2. Manifest SHA-256 check across ALL 4 parts (incl. partitions & otadata) + case-insensitive bootMeta MD5.
{
  const manifest = JSON.parse(read("firmware/manifest.json").toString());
  const makeEl = () => {
    const classes = new Set();
    return {
      classes,
      textContent: "",
      innerHTML: "",
      disabled: false,
      inert: false,
      open: false,
      style: {},
      attributes: {},
      append() {},
      appendChild() {},
      setAttribute(k, v) { this.attributes[k] = v; },
      getAttribute(k) { return this.attributes[k] ?? null; },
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
  globalThis.document = { createElement: makeEl, querySelectorAll: () => [] };
  for (const m of read("index.html").toString().matchAll(/id="([^"]+)"/g)) api.el[m[1]] = makeEl();
  api.state.env = { canFlash: true };
  api.state.manifest = manifest;
  api.state.manifestLoaded = true;

  globalThis.fetch = async (url) => ({
    ok: true,
    arrayBuffer: async () => new Uint8Array(read(url.split("?")[0])).buffer,
  });

  for (const part of manifest.parts) {
    const data = await api.fetchPartBinary(part);
    assert.equal(data.length, part.size);
  }

  // Tampered expected sha256 on partitions.bin & boot_app0.bin MUST be rejected!
  for (const id of ["partitions", "otadata"]) {
    const part = manifest.parts.find((p) => p.id === id);
    const badSha = (part.sha256[0] === "0" ? "1" : "0") + part.sha256.slice(1);
    await assert.rejects(api.fetchPartBinary({ ...part, sha256: badSha }), /SHA-256/);
  }

  // Case-insensitive bootMeta.md5 in preloadBundledBootApp0 succeeds; bad sha256 rejects cleanly.
  const upperManifest = structuredClone(manifest);
  const ota = upperManifest.parts.find((p) => p.id === "otadata");
  ota.md5 = ota.md5.toUpperCase();
  const loadedBoot = await api.preloadBundledBootApp0(upperManifest);
  assert.ok(loadedBoot && loadedBoot.bytes.length === 8192);

  const badBootManifest = structuredClone(manifest);
  badBootManifest.parts.find((p) => p.id === "otadata").sha256 = "0".repeat(64);
  const failedBoot = await api.preloadBundledBootApp0(badBootManifest);
  assert.equal(failedBoot, null);

  // 3. Stepper skipped class + CSS rule presence + error/cancel step state cleanup in runFlashPipeline!
  const stepNodes = {};
  for (const name of ["connect", "verify-chip", "write", "md5", "reset"]) {
    stepNodes[name] = { ...makeEl(), lastElementChild: makeEl() };
  }
  api.el.stepTrack.querySelector = (sel) => {
    const m = sel.match(/data-step="([^"]+)"/);
    return m ? stepNodes[m[1]] : null;
  };
  api.setStepState("md5", "skipped");
  assert.ok(stepNodes.md5.classList.contains("skipped"));
  assert.ok(!stepNodes.md5.classList.contains("done"));
  assert.match(stepNodes.md5.lastElementChild.textContent, /跳过/);
  api.setStepState("md5", "");
  assert.ok(!stepNodes.md5.classList.contains("skipped"));

  const css = read("styles.css").toString();
  assert.match(css, /\.step-item\.skipped\b/);

  // Simulate user cancelling port picker -> connect step must NOT stay stuck active or error!
  const origNav = Object.getOwnPropertyDescriptor(globalThis, "navigator");
  Object.defineProperty(globalThis, "navigator", {
    configurable: true,
    value: {
      serial: {
        requestPort: async () => {
          const e = new Error("No port selected by the user.");
          e.name = "NotFoundError";
          throw e;
        },
      },
    },
  });
  await api.runFlashPipeline(api.snapshotFlashJob());
  assert.ok(!stepNodes.connect.classList.contains("active"));
  assert.ok(!stepNodes.connect.classList.contains("error"));

  // Simulate firmware fetch failure after port selection -> connect step MUST transition to error!
  Object.defineProperty(globalThis, "navigator", {
    configurable: true,
    value: {
      serial: {
        requestPort: async () => ({
          getInfo: () => ({ usbVendorId: 0x303a, usbProductId: 0x1001 }),
          readable: null,
          writable: null,
          close: async () => {},
        }),
      },
    },
  });
  globalThis.fetch = async () => ({ ok: false, status: 503 });
  await api.runFlashPipeline(api.snapshotFlashJob());
  assert.ok(stepNodes.connect.classList.contains("error"));
  assert.ok(!stepNodes.connect.classList.contains("active"));

  if (origNav) Object.defineProperty(globalThis, "navigator", origNav);
  else delete globalThis.navigator;
}

console.log("PASS round 9 web error classification, manifest SHA-256, skipped CSS and stepper failure states");
