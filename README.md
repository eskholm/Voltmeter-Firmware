# VoltMeter firmware

VoltMeter reports battery voltage and board temperature from an ESP32-C3
over Wi-Fi, Bluetooth or both. This repository distributes the application
firmware, build tools and corresponding source. See [settings and diagnostics](firmware/README.md)
for radio modes, alarm limits, button behavior and the eight sensors enabled
by default. The project is licensed under [GPLv3](LICENSE). Keep the bundled
third-party notices with their materials.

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
| First USB install or recovery | `VoltMeter.bin` | **VoltMeter-bootstrap** from the matching full build, with its own `build.json` and checksums |

For web OTA, tap physical **SHOW**, wait for the display to go blank and
open the assigned Wi-Fi IP over HTTP. Select **Firmware update**, choose
the application file, request the code and enter the four digits within
60 seconds. Select **Install and restart**. The temporary CFG hotspot does
not accept uploads. The merged USB image must never be sent to OTA.

The [Actions runs](https://github.com/eskholm/Voltmeter-Firmware/actions/workflows/release.yml)
identify full builds and metadata-only corrections. A notes correction
preserves the binary and version and produces no new USB artifact. Use the
manifest version to identify the public **build** commit. The latest commit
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
