import assert from "node:assert/strict";
import { webcrypto } from "node:crypto";
import { readFileSync } from "node:fs";

globalThis.crypto ??= webcrypto;
const base = new URL("../docs/", import.meta.url);
const read = name => readFileSync(new URL(name, base));
const src = read("app.js").toString().replaceAll('from "./', 'from "' + base.href)
  + "\nexport {state, el, handleLocalFile, hardResetSerialPort, fetchPartBinary, setStepState};";
const api = await import("data:text/javascript;base64," + Buffer.from(src).toString("base64"));
const bytes = new Uint8Array(read("firmware/aquarium.ino.bin"));
const valid = data => api.validateEsp32S3AppBinary(data).ok;
assert(valid(bytes));
assert(!valid(bytes.slice(0, -4096)));
assert(!valid(bytes.slice(0, 65536)));
for (const index of [1, 23, 28, 32, 1024, bytes.length - 33]) {
  const bad = bytes.slice();
  bad[index] ^= 0xff;
  assert(!valid(bad));
}
const fake = () => ({
  append() {}, appendChild() {}, setAttribute() {}, textContent: "",
  classList: { add() {}, remove() {}, toggle() {} },
});
globalThis.document = { createElement: fake, querySelectorAll: () => [] };
const { state, el } = api;
state.env = { canFlash: true };
state.source = "local";
state.localBootApp0 = { md5: "123456789012" };
for (const id of read("index.html").toString().matchAll(/id="([^"]+)"/g)) el[id[1]] = fake();
let resolve;
const first = api.handleLocalFile({ name: "A.bin", arrayBuffer: () => new Promise(r => { resolve = r; }) });
await api.handleLocalFile({ name: "B.bin", arrayBuffer: async () => bytes.buffer });
resolve(bytes.buffer);
await first;
assert.equal(state.localApp.name, "B.bin");
assert.equal(el.btnFlash.disabled, false);
await api.handleLocalFile({ name: "C.bin", arrayBuffer: async () => { throw Error("read error"); } });
assert.equal(state.localApp, null);
assert.equal(el.btnFlash.disabled, true);
const corrupt = bytes.slice();
corrupt[corrupt.length - 1] ^= 1;
await api.handleLocalFile({ name: "digest.bin", arrayBuffer: async () => corrupt.buffer });
assert.equal(state.localApp, null);
let readLarge = false;
await api.handleLocalFile({ name: "large.bin", size: 4e6, arrayBuffer() { readLarge = true; } });
assert(!readLarge);
const parts = JSON.parse(read("firmware/manifest.json")).parts;
globalThis.fetch = async path => ({ ok: true, arrayBuffer: async () => new Uint8Array(read(path.split("?")[0])).buffer });
for (const part of parts) assert.equal((await api.fetchPartBinary(part)).length, part.size);
const app = parts.find(p => p.id === "app0");
await assert.rejects(api.fetchPartBinary({ ...app, size: 1 }), /长度/);
globalThis.fetch = async () => ({ ok: true, arrayBuffer: async () => corrupt.buffer });
await assert.rejects(api.fetchPartBinary(app), /SHA-256/);
assert.equal(await api.hardResetSerialPort({}), false);
assert.equal(await api.hardResetSerialPort({ readable: true, setSignals: async () => { throw Error("failed"); } }), false);
const pulses = [];
assert.equal(await api.hardResetSerialPort({ readable: true, setSignals: async s => pulses.push(s.requestToSend) }), true);
assert.deepEqual(pulses, [true, false]);
const step = { ...fake(), lastElementChild: fake() };
el.stepTrack.querySelector = () => step;
api.setStepState("md5", "skipped");
assert.match(step.lastElementChild.textContent, /跳过/);
api.setStepState("md5", "");
assert.doesNotMatch(step.lastElementChild.textContent, /跳过/);
console.log("PASS round 8 image integrity, selection races, reset and verification status");
