"""Generate the download page and one offline USB installer from a single build."""
import base64
import hashlib
from html import escape
import json
import re
import struct

from project import ROOT

WEB = ROOT / "web/installer"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def validate(manifest, info, image, ota):
    version = manifest["version"]
    build, = manifest["builds"]
    if (not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9._-]*", version)
            or version != info["git_revision"] or manifest["name"] != "VoltMeter"
            or build["chipFamily"] != "ESP32-C3" or info["chip"] != "ESP32-C3"
            or info["flash_size"] != 0x400000
            or build["ota"]["path"] != f"firmware/{version}/VoltMeter.ota.bin"):
        raise SystemExit("Incorrect USB target, release version or OTA path")
    if (len(image) != info["image_bytes"] or sha(image) != info["sha256"]
            or sha(ota) != info["ota_sha256"] or image[0x10000:] != ota
            or hashlib.md5(ota, usedforsecurity=False).hexdigest() != build["ota"]["md5"]
            or any(b[:1] != b"\xe9" or b[12:14] != b"\x05\x00" for b in (image, ota))
            or ota[80:90] != b"voltmeter\0"):
        raise SystemExit("USB image and published VoltMeter application do not match")
    # Check the embedded table even when reusing an existing bootstrap artifact.
    parts = []
    for pos in range(0x8000, 0x9000, 32):
        if image[pos:pos+2] != b"\xaa\x50":
            break
        _, kind, sub, start, size, label, _ = struct.unpack_from("<HBBII16sI", image, pos)
        parts.append(dict(label=label.rstrip(b"\0").decode(), type=kind, subtype=sub,
                          offset=start, size=size))
    layout = {p["label"]: (p["type"], p["subtype"], p["offset"], p["size"]) for p in parts}
    if (parts != info["partition_table"] or len(parts) != len(layout)
            or layout.get("app0") != (0, 16, 0x10000, 0x1C0000)
            or layout.get("app1") != (0, 17, 0x1D0000, 0x1C0000)
            or layout.get("nvs") != (1, 2, 0x390000, 0x70000)
            or info["NVS_offset"] != 0x390000 or len(ota) > 0x1C0000
            or (len(image) + 4095) // 4096 * 4096 >= info["NVS_offset"]):
        raise SystemExit("Unexpected USB partition layout or write range")
    firmware = ROOT / "firmware"
    source = {p.relative_to(firmware).as_posix(): sha(p.read_bytes())
              for p in firmware.rglob("*") if p.is_file() and p.suffix in {".h", ".cpp", ".yaml", ".py"}}
    if source != info["source_sha256"]:
        raise SystemExit("Bootstrap source does not match the firmware checkout")


def package_usb(output):
    manifest = json.loads((output / "manifest.json").read_text())
    info = json.loads((WEB / "build.json").read_text())
    image = (WEB / "VoltMeter.bin").read_bytes()
    ota = (WEB / "VoltMeter.ota.bin").read_bytes()
    validate(manifest, info, image, ota)
    version = manifest["version"]
    entry = manifest["builds"][0]["ota"]
    if (output / entry["path"]).read_bytes() != ota:
        raise SystemExit("Published application differs from USB build")
    note = (ROOT / "firmware/whats-new.txt").read_text().strip()
    if entry["summary"] != f"What's new\n\n{note}":
        raise SystemExit("Installer must match the published release note")

    name = f"VoltMeter-{version}-USB.html"
    path = f"firmware/{version}/{name}"
    template = (WEB / "standalone.html").read_text()
    vendor = WEB / "vendor"
    notices = [ROOT / "LICENSE", ROOT / "firmware/components/captive_portal/LICENSE.esphome",
               *(vendor / f"LICENSE.{dep}" for dep in ("esptool-js", "js-md5", "pako", "atob-lite"))]
    metadata = {k: info[k] for k in ("git_revision", "chip", "flash_size", "image_bytes", "sha256", "NVS_offset")}
    values = {
        "VERSION": version, "NOTE": escape(note), "PATH": path, "FILE": name, "SHA": info["sha256"],
        "NOTICES": escape("\n\n".join(f"{p.name}\n{p.read_text()}" for p in notices)),
        "IMAGE": base64.b64encode(image).decode(), "META": json.dumps(metadata, sort_keys=True),
        "ESP": base64.b64encode((vendor / "esptool-js-0.7.0.js").read_bytes()).decode(),
        "CORE": base64.b64encode((WEB / "installer-core.mjs").read_bytes()).decode(),
        "MD5": (vendor / "md5-0.8.3.js").read_text(),
    }
    if "</script" in values["MD5"].lower():
        raise SystemExit("Unsafe inline script")

    def render(exclude):
        # Remove the other view before substituting. Never re-evaluate note text.
        view = re.sub(f"<!-- {exclude} -->.*?<!-- /{exclude} -->", "", template, flags=re.S)
        return re.sub(r"@@([A-Z0-9]+)@@", lambda m: values[m[1]], view).encode()

    installer = render("DOWNLOAD")
    values["SIZE"] = f"{len(installer) / 1_000_000:.2f}"
    (output / path).write_bytes(installer)
    (output / "index.html").write_bytes(render("INSTALL"))
    files = [entry["path"], path, "index.html"]
    (output / "SHA256SUMS.txt").write_text("".join(
        f"{sha((output / file).read_bytes())}  {file}\n" for file in files))
    print(f"PASS packaged {path}, {len(installer)} bytes, SHA256 {sha(installer)}")
