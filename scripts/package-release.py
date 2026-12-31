#!/usr/bin/python3
"""Build a static ESPHome update feed from the already verified OTA package."""
from pathlib import Path
import hashlib
import json
import re
import shutil
import sys
import subprocess
from project import ROOT, git_revision

if __name__ == "__main__":
    release = git_revision()
    if not re.fullmatch(r"[a-zA-Z0-9._-]+", release) or release.endswith("-dirty"):
        raise SystemExit("Release requires a clean committed Git revision")
    subprocess.run([sys.executable, ROOT / "scripts/package-firmware.py"], check=True)
    package = ROOT / "web/installer"
    metadata = json.loads((package / "build.json").read_text())
    assert metadata["git_revision"] == release
    image = (package / "VoltMeter.ota.bin").read_bytes()
    sha = hashlib.sha256(image).hexdigest()
    assert sha == metadata["ota_sha256"]
    output = ROOT / ".build/release"
    if output.exists():
        shutil.rmtree(output)
    target = output / "firmware" / release
    target.mkdir(parents=True)
    (target / "VoltMeter.ota.bin").write_bytes(image)
    path = f"firmware/{release}/VoltMeter.ota.bin"
    manifest = {
        "name": "VoltMeter",
        "version": release,
        "builds": [{
            "chipFamily": "ESP32-C3",
            "ota": {
                "path": path,
                "md5": hashlib.md5(image, usedforsecurity=False).hexdigest(),
                "summary": f"VoltMeter firmware {release}",
            },
        }],
    }
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    (output / "SHA256SUMS.txt").write_text(f"{sha}  {path}\n")
    (output / ".nojekyll").touch()
    print(f"PASS static OTA feed: {release}, {len(image)} bytes, SHA256 {sha}")
