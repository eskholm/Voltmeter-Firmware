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
from usb_installer import package_usb

def release_summary(*, installer_only):
    path = "firmware/whats-new.txt"
    if not (ROOT / path).is_file():
        raise SystemExit(f"Missing release note in {path}")
    note = (ROOT / path).read_text(encoding="utf-8").strip()
    if not note or not note.isprintable() or len(note) > 180:
        raise SystemExit(f"Write one short release note in {path} (1–180 characters)")
    # Each public sync is one release. Private development commits need not
    # change the note until the next publication.
    if not installer_only and (ROOT / "SOURCE_REVISION").is_file():
        def git(*args):
            return subprocess.check_output(["git", *args], cwd=ROOT, text=True)
        if git("ls-tree", "--name-only", "HEAD^", "--", path).strip():
            previous = git("show", f"HEAD^:{path}").strip()
            if " ".join(note.casefold().split()) == " ".join(previous.casefold().split()):
                raise SystemExit(f"Update {path} for this firmware release")
    return f"What's new\n\n{note}"

if __name__ == "__main__":
    args = sys.argv[1:]
    if args not in ([], ["--notes-only"], ["--installer-only"]):
        raise SystemExit("Usage: package-release.py [--notes-only | --installer-only]")
    summary = release_summary(installer_only=args == ["--installer-only"])
    if args:
        # Edit a verified public release artifact without rebuilding its image.
        output = ROOT / ".build/release"
        if (output / "SOURCE_REVISION").read_bytes() != (ROOT / "SOURCE_REVISION").read_bytes():
            raise SystemExit("Release artifact belongs to another source revision")
        path = output / "manifest.json"
        manifest = json.loads(path.read_text())
        ota = manifest["builds"][0]["ota"]
        if args == ["--notes-only"]:
            ota["summary"] = summary
            path.write_text(json.dumps(manifest, indent=2) + "\n")
            print(f"Updated notes for {manifest['version']}\n{summary}")
        elif ota["summary"] != summary:
            raise SystemExit("Installer-only packaging cannot change the published notes")
        package_usb(output)
        sys.exit(0)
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
                "summary": summary,
            },
        }],
    }
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    package_usb(output)
    (output / ".nojekyll").touch()
    print(summary)
    print(f"PASS static OTA feed: {release}, {len(image)} bytes, SHA256 {sha}")
