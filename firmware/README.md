# VoltMeter firmware

The active configuration is `voltmeter.yaml`. The target is an ESP32-C3 with
4 MB flash. Builds use ESPHome 2026.10.1 and ESP-IDF 5.5.6. Use the existing
OTA application partition and retain NVS, including Wi-Fi, thresholds,
device identity and ADC calibration. No PCB changes are required.

## Publishing

For every firmware release, replace `firmware/whats-new.txt` with one short
English line describing the user-visible change. Use at most 180 characters.
The packager adds the “What's new” heading to the Home Assistant release notes.
Public builds reject missing notes and notes repeated from the previous release.

## Use

Tap SHOW for fresh battery voltage followed by TMP112 board temperature.
The default is three seconds per reading. With saved Wi-Fi and an adequate
supply this opens a ten-minute session. The firmware checks for updates after
the display sequence and an API state subscription. Use Home Assistant's
Firmware entity to install an available release. The web uploader on the
station IP needs a separate one-time display code and the OTA application
image. Do not send the merged USB factory image to the OTA endpoint.

The ESPHome API and local web settings are open to users on the same network.
Use a trusted LAN. Hold SHOW for ten seconds to open the five-minute CFG
hotspot. First-time setup can wait up to 15 minutes after Wi-Fi association
for a Home Assistant subscription. Paired scheduled reports normally wait
up to six seconds for that subscription. A short reply window allows a
setting change without turning a routine report into a ten-minute session.

Select 12 V or 24 V explicitly to enable alarms. Each profile has its own
warning, critical and charging thresholds. The reported charging state is
inferred from voltage. Defaults are 13.50/13.20 V and 27.00/26.40 V.
An active charging indication can extend a live Wi-Fi session. A session
takes a fresh reading each minute. Outside a live session the regular
measurement period is 30 minutes. Independent reporting intervals are
1, 15, 30, 60, 120, 240, 720 and 1440 minutes. The default is 60 minutes.

An initial low reading requires confirmation ten seconds later. Confirmed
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

## Hardware settings

Home Assistant and the Hardware section of the portal use the same validated
NVS record. Saving an unchanged value does not rewrite it. Restore defaults
clears the battery selection and resets these controls, retaining calibration
and Wi-Fi. Status and pairing screens always use 5 mA and 25% brightness.

| Control | Range or options | Default |
| --- | --- | --- |
| Display | 1–100%, 5/10/15 mA, 1–8 s per reading | 25%, 15 mA, 3 s |
| Green LED | 0–100%, Off / Online / Connection status | 100%, Online |
| Buzzer | 1–5 kHz in 100 Hz steps, three patterns | 4 kHz, Standard |
| Wi-Fi | TX limit 2–20 dBm, NONE / LIGHT / HIGH | 20 dBm, LIGHT |
| BLE reports | −12 to +9 dBm in 3 dB steps, 100–500 ms intervals, 1–5 s window | +3 dBm, 100 ms, 2 s |
| CPU | Fixed 80 MHz, 40–80 MHz DFS, DFS with automatic light sleep | Fixed |
| TMP112 monitoring in deep sleep | Off / Enabled, high limit 0–80 °C | Off, 45 °C |

Online lights the LED when the API is subscribed. Connection status adds
short flashes during association and subscription, and faster flashes during
an update. Remote SHOW requests a new reading only during a live session.
The physical SHOW button generates single_press and long_press events. With
no subscriber, at most one event of each kind is held for the next connected
report. The event delivery time can therefore be later than the press.

Wi-Fi power saving is separate from CPU frequency scaling. OTA requests
Wi-Fi NONE. The Wi-Fi diagnostic reports the driver setting at sample time.
The TX limit may be rounded or capped by the driver. Reducing power can
reduce range. For automatic light sleep, switch the LED off and disconnect
USB. Firmware permits it only when idle between operations in a live
session. Driver locks and traffic may still prevent it. The CPU policy
diagnostic does not measure the time spent in light sleep.

## Phone setup without joining Wi-Fi

Hold SHOW until CFG. Use a BLE client such as nRF Connect to connect to
VM CFG within the physical setup window. A valid battery reading of at
least 10.4 V is required. Automatic first-time provisioning does not enable
this service. Pair with 00 followed by the four digits shown on the display.
Allow up to one minute to pair. One link is accepted per opening. The service
requires Secure Connections with passkey authentication and does not bond.

* Service 6f85b500-6ac8-44b2-9884-c7009c53a226
* Characteristic 6f85b501-6ac8-44b2-9884-c7009c53a226

Write one UTF-8 setting at a time with response, no newline, up to 20 bytes.
Examples are shown below. Radio values are Wi-Fi, Bluetooth or Both.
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
