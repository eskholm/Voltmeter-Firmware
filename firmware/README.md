# VoltMeter firmware

The active configuration is `voltmeter.yaml`. The target is an ESP32-C3 with
4 MB flash. Builds use ESPHome 2026.10.1 and ESP-IDF 5.5.6. Use the existing
OTA application partition and retain NVS, including Wi-Fi, thresholds,
device identity and ADC calibration. No PCB changes are required.

## Publishing

Maintainers should follow `docs/firmware-release.md` in the private source
repository. For each publication, replace [whats-new.txt](whats-new.txt)
with one English line of at most 180 characters explaining what changed
for users. Omit the heading. The packager adds **What's new** in
`builds[0].ota.summary` for Home Assistant. The public check compares
notes with the parent commit, ignoring case and whitespace. Empty, missing,
multiline, oversized or repeated text stops publication.

The [public manifest](https://eskholm.github.io/Voltmeter-Firmware/manifest.json)
identifies the offered application version. `SOURCE_REVISION` in the public
distribution records the last synchronized source commit. The
[deployed revision](https://eskholm.github.io/Voltmeter-Firmware/SOURCE_REVISION)
identifies the source accompanying the live image. A release-note correction
can update the manifest while preserving the original version and image.
Use the [published SHA-256 list](https://eskholm.github.io/Voltmeter-Firmware/SHA256SUMS.txt)
to verify the matching application file.

## Use

Tap **SHOW** for fresh battery voltage followed by TMP112 board temperature.
The default is three seconds per reading. With saved Wi-Fi and a valid
battery reading of at least 10.4 V this opens a ten-minute session.
Use `http://<device-IP>/` for local settings during a Wi-Fi connection.

To configure on a USB charger, leave the battery disconnected and apply
USB power. A power-on with Wi-Fi enabled and saved opens the same ten-minute
window. Tap **SHOW** to reopen it, or hold for ten seconds for `CFG`.
Automatic USB startup shows `InIt`, `Conn`, `HA` and, on subscription,
`donE`. Without a subscription after six seconds on Wi-Fi, `Err2` appears
for three seconds. The web interface stays available for the session.
All 48 ADC conversions must indicate a near-zero input. The board cannot
distinguish an open input from a signal stuck at zero. Battery voltage is
unavailable, and USB alone cannot authorize OTA or BLE transmissions.

The ESPHome API on port 6053 and local HTTP interface accept changes
without authentication. Use a trusted LAN. Hold **SHOW** for ten seconds
to open the five-minute `CFG` hotspot. Connect to `Voltmeter-XXXXXX` and
open `http://192.168.4.1/`. Save the device settings before saving Wi-Fi.
First-time setup allows up to 15 minutes after Wi-Fi association for a Home
Assistant subscription. Paired scheduled reports normally wait up to six
seconds. A two-second reply window allows a setting change without starting
a ten-minute session.

Save **12 V** or **24 V** explicitly on the web page or through authenticated
BLE setup. **Unconfigured** disables battery alarms and inferred charging.
Each profile retains its own settings.

| Battery mode | Warning / Critical | Charging inferred start / stop |
| --- | --- | --- |
| 12 V | 12.00 / 10.50 V | 13.50 / 13.20 V |
| 24 V | 24.00 / 21.00 V | 27.00 / 26.40 V |

These are defaults. Adjust the charging thresholds in Home Assistant.
**Charging inferred** turns on at or above the start limit and off at or below
the stop limit. It does not measure charging current. A float supply can keep Wi-Fi online
indefinitely. Each live session takes a fresh reading every minute. Outside
live sessions the regular measurement period is 30 minutes. Independent
reporting intervals are 1, 15, 30, 60, 120, 240, 720 and 1440 minutes.
The default is 60 minutes.

**Radio mode** defaults to **Both**. Wi-Fi uses ESPHome, and Bluetooth
uses public BTHome v2 advertisements. **Bluetooth** alone keeps the
scheduled reporting interval during inferred charging. Physical SHOW
can temporarily use saved Wi-Fi in this mode. **Wi-Fi** alone suppresses
routine advertisements. The physical BLE setup procedure remains separate.

An initial low reading schedules confirmation ten seconds later. Confirmed
alarms use a 25-second measurement deadline. Warning sounds every five
seconds and critical every three. The normal pattern is one 150 ms tone or
two 150 ms tones separated by 150 ms. Short uses 100 ms pulses and gaps.
Triple critical adds a third 150 ms pulse for critical alarms. The supply
gates remain 10.4 V for ordinary radio traffic and 8 V for local alarms.

## Home Assistant defaults

New installations enable eight sensors by default. These cover battery voltage,
TMP112 board temperature, battery mode, inferred charging, low and critical
battery alarms, and the validity of voltage and temperature readings. The other
42 sensors and six current model inputs are disabled by default. Enable any of
them on the ESPHome device page as needed, including the TMP112 previous sleep
alert when using sleep monitoring. Existing registry choices survive firmware
updates. Measurements, BTHome packets and local alarms are unchanged.

**Measurement counter** counts acquisitions. **Report counter** counts report
attempts. With BTHome enabled, **Count** carries the same report sequence.
Look at the last report time when checking freshness. An unchanged value
may be absent from HA history. The BTHome device exposes readings separately
and cannot receive firmware updates.

## Firmware updates

1. Use an active Wi-Fi session with a healthy supply. Tap physical **SHOW**
   or use inferred charging with Wi-Fi reporting enabled. The native updater
   requires a valid reading of at least 10.4 V, no confirmed Critical alarm
   and an ESPHome subscription.
2. The board checks after the live connection subscribes, or during an
   eligible routine report when its six-hour deadline is due. If the
   version or notes look stale, call `homeassistant.update_entity` on this
   device's **Firmware** entity while online. Across deep sleep the device
   caches the latest version only.
3. In **Settings → System → Updates**, check **What's new** and compare
   the offered revision with the manifest. Install once. Version comparison uses
   equality, so even an older image can appear as an update.
4. After the reboot, `InIt` should clear at the first Wi-Fi handoff. Confirm
   the installed revision, settings and a fresh report in HA. Check the
   following minute report during the post-update session.

The local web updater uses a different procedure. Tap physical SHOW, wait
for the temperature page to close, then use **Firmware update** at the
assigned Wi-Fi address. Select `VoltMeter.ota.bin` and request the one-time
four-digit code. Enter it within 60 seconds. A new attempt requires another
physical press. Only use trusted files on a trusted LAN.

Keep the board powered and Wi-Fi available during the first boot. A valid
battery measurement and a station connection allow firmware confirmation.
If the board resets first, the rollback-enabled bootloader can return to
the previous slot. Use the merged `VoltMeter.bin` only for USB installation
or recovery, preserving NVS.

## Hardware settings

Home Assistant and the Hardware section of the portal use the same validated
NVS record. Saving an unchanged value does not rewrite it. Restore defaults
clears the battery selection and resets these controls, retaining calibration
and Wi-Fi. Status and pairing screens always use 5 mA and 25% brightness.

| Control | Range or options | Default |
| --- | --- | --- |
| Display | 1–100%, 5/10/15 mA, 1–8 s per reading | 25%, 15 mA, 3 s |
| Green LED | 0–100%, Off / Online / Connection status | 100%, Online |
| Buzzer | 1–5 kHz in 100 Hz steps, Standard / Short / Triple critical | 4 kHz, Standard |
| Wi-Fi | TX limit 2–20 dBm in 1 dB steps, NONE / LIGHT / HIGH | 20 dBm, LIGHT |
| BLE reports | −12 to +9 dBm in 3 dB steps, 100–500 ms interval in 10 ms steps, 1000–5000 ms window in 100 ms steps | +3 dBm, 100 ms, 2000 ms |
| CPU | Fixed 80 MHz, 40–80 MHz DFS, DFS with automatic light sleep | Fixed |
| TMP112 monitoring in deep sleep | Off / Enabled, high limit 0–80 °C | Off, 45 °C |
| Current model | Sleep 0–100,000 µA, awake baseline and four increments each 0–500,000 µA | All zero, estimate unavailable |

Online lights the LED when the API is subscribed. Connection status adds
short flashes during association and subscription, and faster flashes during
an update. Remote SHOW requests a fresh reading during a live session without
extending it or authorizing a web upload. The physical SHOW button generates
`single_press` and `long_press` events. With no subscriber, at most one
event of each kind is held for the next connected
report. The event delivery time can therefore be later than the press.

Wi-Fi power saving is separate from CPU frequency scaling. OTA requests
Wi-Fi NONE. The Wi-Fi diagnostic reports the driver setting at sample time.
The TX limit may be rounded or capped by the driver. Reducing power can
reduce range. For automatic light sleep, switch the LED off and disconnect
USB. Firmware permits it only when idle between operations in a live
session. Driver locks and traffic may still prevent it. The CPU policy
diagnostic does not measure the time spent in light sleep.

## Phone setup without joining Wi-Fi

Hold SHOW until `CFG`. Use a BLE client such as nRF Connect to connect to
`VM CFG` within the physical setup window. A valid battery reading of at
least 10.4 V is required. Automatic first-time provisioning does not enable
this service. Pair with 00 followed by the four digits shown on the display.
Allow up to one minute to pair. One link is accepted per opening. The service
requires Secure Connections with passkey authentication and does not bond.

* Service `6f85b500-6ac8-44b2-9884-c7009c53a226`
* Characteristic `6f85b501-6ac8-44b2-9884-c7009c53a226`

Write one UTF-8 setting at a time with response, no newline, up to 20 bytes.
Examples are shown below. Radio values are `Wi-Fi`, `Bluetooth` or `Both`.
Use minutes for `report`, volts for the thresholds and milliseconds for
`interval` and `window`. The `trim` setting adds −10.0 to +10.0 °C
in 0.1 °C steps to the TMP112 reading.
The ordinary BTHome advertisements remain unencrypted and non-connectable.
Changing Wi-Fi credentials and performing OTA are outside the BLE service.

~~~
mode=12
report=30
warn12=12.10
crit12=10.60
warn24=24.20
crit24=21.20
audible=1
trim=-1.5
radio=Both
dbm=3
interval=100
window=2000
~~~

## Diagnostics and limits

* ADC mean, minimum, maximum, peak-to-peak and population standard deviation
  use the same 48 raw conversions as each three-batch measurement. A failed
  conversion invalidates the window. Only calibrated voltage drives alarms.
* The TMP112 measures the board. The chip sensor measures the ESP32.
  Optional sleep monitoring uses the TMP112 high threshold with 2 °C
  hysteresis and one conversion every four seconds. The high threshold
  accounts for the temperature offset. The ALERT signal cannot wake the
  processor. A latched event is queried on the next wake. High has priority
  over Unknown, Clear and Off until a subscribed report. Short intervals or
  uncertain bus results may return Unknown. Short peaks can be missed. No peak
  temperature or timestamp is inferred. This feature adds sensor current.
* The portal lists the last 32 acquisitions with elapsed age. RTC history,
  extrema, activity and failure counters survive ordinary deep sleep but reset
  after a restart or loss of supply. Wi-Fi enabled time, BLE windows, display
  and buzzer times may overlap. The BLE window includes controller startup.
  Estimated deep sleep includes some shutdown and early boot overhead.
* Estimated average current remains unavailable until all six Model values
  have been set to positive measured currents in µA at the same input voltage.
  Measure sleep and awake with accessories off. Enter only the additional
  current for Wi-Fi, BLE, display and buzzer. Their time-weighted contributions
  are added to the baseline. The result in mA is a model since restart.
  Recalibrate when settings, load or supply voltage change. The board has no
  current shunt. The model cannot determine capacity or state of charge.
* A connected USB Serial/JTAG host receives a read-only diagnostic line at
  each acquisition. USB host detection cannot identify the power source.
  GPIO18/19 remain dedicated to USB. Use BOOT and RESET for ROM recovery.

Host tests exercise production code with simulated I/O. Physical RF range,
phone pairing, current consumption, USB operation, thermal response, display
brightness and actual sleep transitions require a test on the assembled unit.
