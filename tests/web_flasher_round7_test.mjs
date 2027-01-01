import assert from "node:assert/strict";
import fs from "node:fs";
import { classifyFlashError } from "../docs/compat.mjs";

// Load the actual module without a DOM. Expose private helpers only in this test process.
const base = new URL("../docs/", import.meta.url);
const src = fs.readFileSync(new URL("app.js", base), "utf8")
  .replaceAll('from "./', 'from "' + base.href)
  + "\nexport { state, el, snapshotFlashJob, validateTaskParts, handleCopyShareLinkClick, applySettingsFromModal, setSource };";
const app = await import("data:text/javascript;base64," + Buffer.from(src).toString("base64"));
const { state, el, snapshotFlashJob, validateTaskParts, handleCopyShareLinkClick } = app;
state.manifest = JSON.parse(fs.readFileSync(new URL("firmware/manifest.json", base), "utf8"));
const original = snapshotFlashJob();
const parts = specs => specs.map(p => ({id: p.id, address: p.offset, data: new Uint8Array(1)}));
const two = parts(original.manifest.upgradeParts);
const four = parts(original.manifest.parts);
state.isFlashing = true;
app.applySettingsFromModal();
app.setSource("local");
assert.equal(state.source, "online");
state.settings.mode = "wipe";
state.settings.md5Verify = false;
state.manifest = null;
assert.equal(original.settings.mode, "upgrade");
assert.equal(original.settings.md5Verify, true);
assert.throws(() => { original.settings.mode = "wipe"; });
validateTaskParts(original, two);
assert.throws(() => validateTaskParts(original, four));
assert.throws(() => validateTaskParts(snapshotFlashJob(), four));
assert.throws(() => validateTaskParts({ ...snapshotFlashJob(), confirmed: true }, two));
assert.throws(() => validateTaskParts(original, [two[0],two[0]]));
assert.throws(() => validateTaskParts(original, [two[0],{...two[1],address:0}]));

const node = () => ({classList: {add(){},remove(){}}});
el.btnCopyShareLink = node();
el.copyLinkFeedback = node();
el.manualCopyBox = node();
el.manualCopyInput = {...node(),focus(){},select(){},setSelectionRange(){}};
state.env = {state:"wechat"};
const clipboard = { writeText: async () => {} };
globalThis.window = { location: {href:"https://example.org/flash/"},navigator:{clipboard} };
await handleCopyShareLinkClick();
assert.match(el.btnCopyShareLink.textContent,/已复制/);
clipboard.writeText = async () => { throw new Error("denied"); };
await handleCopyShareLinkClick();
assert.doesNotMatch(el.btnCopyShareLink.textContent,/已复制/);
assert.match(el.copyLinkFeedback.textContent,/手动复制/);
assert.equal(el.manualCopyInput.value,window.location.href);
let finish;
clipboard.writeText = () => new Promise(resolve => {finish=resolve;});
const old = handleCopyShareLinkClick();
clipboard.writeText = async () => {throw new Error("denied");};
await handleCopyShareLinkClick();
finish();
await old;
assert.doesNotMatch(el.btnCopyShareLink.textContent,/已复制/);
delete globalThis.window;

for (const stage of ["write","verify-chip"]) {
  const e = classifyFlashError({name:"NotFoundError",message:"device lost"},{stage,deviceLost:true});
  assert.equal(e.category,"disconnected");
  assert.equal(e.cancelled,false);
}
assert.equal(classifyFlashError({name:"NotFoundError"},{stage:"write"}).category,"disconnected");
assert.equal(classifyFlashError({name:"NotFoundError"},{stage:"request-port"}).category,"cancelled");
console.log("PASS round 7 web task isolation, partition checks, clipboard races and disconnects");
