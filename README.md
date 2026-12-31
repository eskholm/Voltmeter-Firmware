# VoltMeter firmware

VoltMeter reports battery voltage and board temperature from an ESP32-C3
over Wi-Fi, Bluetooth or both. This repository distributes the application
firmware, build tools and corresponding source. See [settings and diagnostics](firmware/README.md)
for radio modes, alarm limits, button behavior and the eight sensors enabled
by default. The project is licensed under [GPLv3](LICENSE). Keep the bundled
third-party notices with their materials.

## Install or recover over USB

1. Download `VoltMeter-<version>-USB.html` from the
   [release page](https://eskholm.github.io/Voltmeter-Firmware/).
   Check the version and compare the file's SHA-256 with its entry in
   [SHA256SUMS.txt](https://eskholm.github.io/Voltmeter-Firmware/SHA256SUMS.txt).
   Open the saved file in desktop Chrome or Edge with Web Serial enabled.
   The firmware and installer are included. No network connection, server
   or other files are needed after download. For immediate use online,
   select **Open in browser** on the release page.
2. Disconnect the battery and USB before opening the enclosure. Hold **BOOT**,
   connect a USB-C data cable, wait at least one second and release **BOOT**.
   If USB is already connected, hold **BOOT**, tap **RESET**, wait one second
   and release **BOOT**.
3. Close other serial clients. Select **Connect and install** and choose
   **Espressif USB Serial/JTAG**. Keep the computer awake and the cable
   connected through verification. The installer writes the merged
   `VoltMeter.bin` without a full-chip erase. All written sectors precede
   the settings partition (NVS) at `0x390000`.
4. If the board stays in download mode, release **BOOT** and tap **RESET**.
   Check the running version on the device's web page or in Home Assistant
   before repeating a write.

## Update through Home Assistant

1. Use a stable supply. Tap **SHOW** on the device and wait for voltage and
   temperature to disappear. With saved Wi-Fi and adequate supply this opens
   a ten-minute session. The default green LED indicates an ESPHome subscription.
2. Open **Settings → System → Updates**. Select **VoltMeter** and read
   **What's new**. If the device is already online and the offer is stale,
   refresh its own **Firmware** update entity with `homeassistant.update_entity`.
   A sleeping device cannot receive a request.
3. Check the version in the [live manifest](https://eskholm.github.io/Voltmeter-Firmware/manifest.json).
   Install only the intended release. Keep power connected. Confirm the
   installed version and a fresh voltage reading after restart. A successful
   download alone does not confirm the boot.

This requires managed OTA, a live Wi-Fi session with an ESPHome subscription,
a valid battery reading of at least 10.4 V and no confirmed Critical alarm. A BTHome-only receiver
cannot install an update. With **Bluetooth** selected, physical SHOW can
temporarily bring up saved Wi-Fi. ESPHome and HTTP allow unauthenticated
LAN access. Use a trusted network. BTHome broadcasts are public.

## Choose a file

| Purpose | File | Source |
| --- | --- | --- |
| Local web upload | `VoltMeter.ota.bin` | `builds[0].ota.path` relative to the manifest URL, or the matching **VoltMeter-release** artifact |
| First USB install or recovery | `VoltMeter-<version>-USB.html` | [Release page](https://eskholm.github.io/Voltmeter-Firmware/) or `firmware/<version>/` in **VoltMeter-release** |
| Raw USB image for developers | `VoltMeter.bin` | **VoltMeter-bootstrap** from the matching full build, with its own `build.json` and checksums |

For web OTA, tap physical **SHOW**, wait for the display to go blank and
open the assigned Wi-Fi IP over HTTP. Select **Firmware update**, choose
the application file, request the code and enter the four digits within
60 seconds. Select **Install and restart**. The temporary CFG hotspot does
not accept uploads. The merged USB image must never be sent to OTA.

GitHub Pages serves the latest release only. Earlier installers and their
checksums remain available in the matching **VoltMeter-release** artifacts
until they expire. Keep a copy for offline recovery.
The [Actions runs](https://github.com/eskholm/Voltmeter-Firmware/actions/workflows/release.yml)
identify full builds and metadata-only corrections. A correction to
**What's new** regenerates the HTML with the original firmware and version.
The HTML checksum can change. Use the checksum list from the same run.

Use the manifest version to identify the public **build** commit. The latest commit
can be a documentation edit. [SOURCE_REVISION](SOURCE_REVISION) records the
latest synchronized upstream revision. Check the [deployed source revision](https://eskholm.github.io/Voltmeter-Firmware/SOURCE_REVISION)
for the image currently being served. Compare the downloaded image against
the matching release artifact's `SHA256SUMS.txt`.

## Build locally

Use a clean checkout with Git history, Python 3.13, Node.js LTS and g++ with
C++17 support. Run from the repository root on Linux. ESPHome 2026.10.1
installs the ESP-IDF 5.5.6 toolchain and downloads upstream dependencies.

```bash
set -euo pipefail
python3.13 -m venv .venv
. .venv/bin/activate
python -m pip install -r firmware/requirements.txt
mkdir -p docs/verification web/installer
python scripts/test-consumer.py
python scripts/test-consumer-extended.py
python scripts/test-portal.py
export VOLTMETER_MANIFEST_URL=https://eskholm.github.io/Voltmeter-Firmware/manifest.json
python scripts/compile.py
python scripts/package-firmware.py
(cd web/installer && sha256sum -c SHA256SUMS.txt)
```

These commands create local files without flashing or publishing. A local
rebuild may have a different version or checksum. Use the published artifact
when exact bytes matter. For publication, follow [the release rules](AGENTS.md).
The [ESPHome](https://github.com/esphome/esphome/tree/2026.10.1) and
[ESP-IDF](https://github.com/espressif/esp-idf/tree/v5.5.6) sources remain upstream.
