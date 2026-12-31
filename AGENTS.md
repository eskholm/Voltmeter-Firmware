# VoltMeter distribution instructions

This is the public distribution repository. Treat `firmware/`, `scripts/`,
`tests/`, `LICENSE` and `SOURCE_REVISION` as synchronized files. Prepare fixes
upstream and review the exact export. Keep the public workflow, this guide
and the root README independent of the sync. Never publish credentials,
private documentation, development history or device-specific data.

## Before publishing

- Obtain approval for merge and publication. Treat installation on a device
  as a separate authorized operation. Verify the public base SHA first.
- Each new image needs a new full source commit in `SOURCE_REVISION` and a
  specific English line of at most 180 characters in [whats-new.txt](firmware/whats-new.txt).
  Describe the user-visible result. Omit the heading. The packager adds
  **What's new** and rejects empty, malformed or repeated text. Compare to the
  previous live release too. Keep Git history including the first parent.
- Follow [the build instructions](README.md#build-locally). For a clean release
  candidate with a new note relative to `HEAD^`, use
  `python scripts/package-release.py` in place of
  `python scripts/package-firmware.py`. Check the image with
  `(cd .build/release && sha256sum -c SHA256SUMS.txt)`. The candidate
  checkout identity is the version, so CI on public main is authoritative.
  For an ordinary rebuild after a documentation edit, keep using
  `package-firmware.py`. The release check rejects unchanged notes.
- Review [the workflow](.github/workflows/release.yml). Pushes to main
  affecting distributed inputs trigger it. Markdown-only edits do not.
  Do not dispatch a release to check a documentation change.

## Confirm the result

Check the build, Pages deploy and served [manifest](https://eskholm.github.io/Voltmeter-Firmware/manifest.json).
Verify ESP32-C3, version, path, MD5, exact summary and downloaded bytes
against the release artifact, its SHA-256 list and source identity. Retain the
previous release and bootstrap files. Do not equate public main with the live
version. A different older version can also appear as an update.

For a **notes correction** keep the image inputs and SOURCE_REVISION unchanged.
Sync only the corrected note. The workflow reuses the last successful release
artifact, checks its hashes and source, then runs the packager with
`--notes-only`. Verify that only the summary changed in the manifest and
that the image bytes are identical. If the artifact is missing or provenance
differs, stop and investigate. Do not rebuild an image under the old identity.
No reinstall is needed.

For an authorized installation, confirm installed and offered versions on
the intended device before and after the operation. Read back the HA release
notes and fresh telemetry. Record limitations. Never force a retry after a
timeout without checking the device state first.
