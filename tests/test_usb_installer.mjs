// Run from the repository root after scripts/package-release.py.
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { readFileSync } from "node:fs";
import { runInNewContext } from "node:vm";
import { inflateSync } from "node:zlib";

const release = ".build/release/";
const source = "web/installer/";
const read = path => readFileSync(path, "utf8");
const manifest = JSON.parse(read(release + "manifest.json"));
const { version, builds: [{ ota }] } = manifest;
const path = `firmware/${version}/VoltMeter-${version}-USB.html`;
const index = read(release + "index.html");
const links = index.match(/<a\s[^>]*>/gi) ?? [];
assert.ok(links.some(link => /\sdownload(?:\s|=|>)/i.test(link) &&
  link.includes(`href="${path}"`)), "Missing versioned USB download");

const html = read(release + path);
const sums = read(release + "SHA256SUMS.txt").split("\n");
for (const [file, contents] of [["index.html", index], [path, html]]) {
  const hash = createHash("sha256").update(contents).digest("hex");
  assert.ok(sums.includes(`${hash}  ${file}`), `Missing or incorrect SHA-256 for ${file}`);
}
assert.ok(!/<script\b[^>]*\ssrc\s*=/i.test(html), "External script in standalone installer");
function script(id, type) {
  const opening = `<script id="${id}"${type ? ` type="${type}"` : ""}>`;
  const start = html.indexOf(opening);
  const end = html.indexOf("</script>", start);
  assert.ok(start >= 0 && end > start, `Missing embedded ${id}`);
  return html.slice(start + opening.length, end).trim();
}

const data = readFileSync(source + "VoltMeter.bin");
assert.ok(script("image", "application/octet-stream") === data.toString("base64"),
  "USB image differs from the packaged factory image");
assert.ok(data.subarray(0x10000).equals(readFileSync(release + ota.path)),
  "USB and OTA applications differ");
const image = new Uint8Array(data);
const metadata = JSON.parse(script("metadata", "application/json"));
const build = JSON.parse(read(source + "build.json"));
assert.equal(build.git_revision, version);
assert.equal(metadata.image_bytes, data.length);
for (const key of ["git_revision", "chip", "flash_size", "NVS_offset", "sha256"]) {
  assert.equal(metadata[key], build[key]);
}

// Import the exact inline modules, including the shipped esptool writeFlash implementation.
const modules = [...html.matchAll(/\bfrom\s*["'](data:text\/javascript;base64,[A-Za-z0-9+/=]+)["']/g)];
assert.equal(modules.length, 2);
async function embedded(index, file) {
  const uri = modules[index][1];
  assert.ok(uri === "data:text/javascript;base64," + readFileSync(source + file).toString("base64"),
    `Stale embedded module ${file}`);
  return import(uri);
}
const { ESPLoader: ShippedLoader } = await embedded(0, "vendor/esptool-js-0.7.0.js");
const { installFirmware } = await embedded(1, "installer-core.mjs");
const md5Script = script("md5");
assert.ok(md5Script === read(source + "vendor/md5-0.8.3.js").trim(), "Stale embedded MD5 library");
const window = {};
runInNewContext(md5Script, { window, ArrayBuffer, Uint8Array, Int32Array });
const digest = bytes => createHash("md5").update(bytes).digest("hex");
assert.equal(window.md5(image), digest(data));

// Emulate only the device/serial boundary. Reconstruct the actual compressed transfer.
let events = [], chipId = 5, corrupt = false;
class Transport {
  constructor() { events.push("open"); }
  getInfo() { return "Mock USB"; }
  trace() {}
  async disconnect() { events.push("close"); }
}
class ESPLoader extends ShippedLoader {
  info() {}
  async main() {
    this.IS_STUB = true;
    this.chip = this.romFromChipId(chipId);
    return this.chip.CHIP_NAME;
  }
  async eraseFlash() { assert.fail("Unexpected full erase"); }
  async flashDeflBegin(size, packed, address) {
    events.push("write");
    assert.equal(address, 0);
    assert.equal(size, data.length);
    assert.ok(Math.ceil(size / 4096) * 4096 <= 0x390000);
    this.blocks = [];
    return Math.ceil(packed / this.FLASH_WRITE_SIZE);
  }
  async flashDeflBlock(block, sequence) {
    assert.equal(sequence, this.blocks.length);
    this.blocks.push(block);
  }
  async flashDeflFinish() { events.push("finish"); }
  async flashMd5sum(address, size) {
    events.push("verify");
    assert.equal(address, 0);
    assert.equal(size, data.length);
    const flashed = inflateSync(Buffer.concat(this.blocks));
    assert.ok(flashed.equals(data), "Flash contents differ from the factory image");
    if (corrupt) flashed[0] ^= 1;
    return digest(flashed);
  }
  async after(method) { events.push(method); }
}

const options = { ESPLoader, Transport, port: {}, image, metadata, md5: window.md5 };
const overflow = new Uint8Array(0x390001);
overflow[0] = 0xe9;
await assert.rejects(installFirmware({ ...options, image: overflow }), /overwrite saved device settings/);
await assert.rejects(installFirmware({ ...options, metadata: { ...metadata, sha256: "" } }), /checksum/);
assert.deepEqual(events, []);
chipId = 9; // ESP32-S3
await assert.rejects(installFirmware(options), /not an ESP32-C3/);
assert.deepEqual(events, ["open", "close"]);
chipId = 5; // ESP32-C3
events = [];
await installFirmware(options);
assert.deepEqual(events, ["open", "write", "finish", "verify", "hard_reset", "close"]);
events = [];
corrupt = true;
await assert.rejects(installFirmware(options), /MD5 of file does not match data/);
assert.deepEqual(events, ["open", "write", "finish", "verify", "close"]);
console.log(`PASS ${path}: embedded image, OTA match, bundled modules, compressed write and guards (mock USB).`);
