# VoltMeter firmware

Public distribution of VoltMeter application firmware and corresponding firmware
source, licensed under GPLv3 (see LICENSE and the bundled third-party notices).
The hardware design, assembly files and private project documentation are not
part of this distribution.

## Firmware updates

The ESPHome managed update feed is published at
https://eskholm.github.io/Voltmeter-Firmware/manifest.json.
Versions correspond to commits in this repository. SOURCE_REVISION identifies
the upstream private development commit whose firmware and build/test scripts
were synchronized. GitHub Actions builds and verifies the exact synchronized
source and publishes the application image and manifest together.

To bootstrap an existing device, obtain VoltMeter.ota.bin from the release
artifact or the manifest's version-specific path, and use the existing
physical-code OTA mechanism. Thereafter use the Firmware update entity in
Home Assistant while the device is online in a SHOW or charging session.
Do not flash the factory USB image as an OTA image.

## Build from source

On a Linux host with Python 3.13, Node.js and a C++ compiler:

```sh
python3 -m venv .venv
. .venv/bin/activate
pip install -r firmware/requirements.txt
mkdir -p docs/verification web/installer
python scripts/test-consumer.py
python scripts/test-consumer-extended.py
python scripts/test-portal.py
export VOLTMETER_MANIFEST_URL=https://eskholm.github.io/Voltmeter-Firmware/manifest.json
python scripts/compile.py
python scripts/package-release.py
```

ESPHome 2026.10.1 downloads its pinned ESP-IDF 5.5.6 toolchain and upstream
dependencies. The original source and build scripts are included here; upstream
components remain available from their respective projects, including
https://github.com/esphome/esphome/tree/2026.10.1 and
https://github.com/espressif/esp-idf/tree/v5.5.6.
The output is in .build/release and web/installer. Build outputs do not overwrite
device credentials or calibration when uploaded via the application OTA route.
Host tests and compilation do not constitute a physical device or HA test.
