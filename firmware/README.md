# VoltMeter firmware

`voltmeter.yaml` is the only active firmware configuration. It uses pinned
ESPHome2026.10.1 / ESP-IDF5.5.6 and an ESP32-C3 at80MHz. See
[developer commands](../docs/development.md) and
[programming/setup/recovery](../docs/programming.md).

## Measurements, reports and repeating alarms

Voltage is measured every30min by default. Reporting is independently configurable
at15/30/60/120/240/720/1440min (60min default), with fresh voltage and TMP112 temperature before starting radio. TMP112 uses
a bounded one-shot conversion and verified shutdown; failed reads are unavailable.
The existing ESP32 chip-temperature diagnostic is retained separately and does
not represent ambient temperature. A first low reading starts a10s
confirmation deadline; two consecutive qualifying measurements confirm the alarm.
While confirmed, a25s monitoring wake deadline reserves5s for boot/acquisition so
completed measurements can meet the30s requirement. Verify this on hardware.

Warning produces150ms of4kHz PWM every5s. Critical takes precedence and produces
150ms ON /150ms OFF /150ms ON every3s. There is no repetition limit. The MCU
sleeps between pulses and measurements; outside setup, Wi-Fi is enabled for scheduled or
explicit reports and a newly confirmed Critical transition. Recovery clears sound
locally without waiting for a network. Invalid readings retain confirmed alarms,
break pending confirmation, expose invalid status and retry at2s at most3times,
then fall back to normal/alarm monitoring. RTC state is reset after power loss.

The confirmed software battery mode selects one of two persistent threshold profiles.
Factory-new and migrated devices remain Unconfigured until12V or24V is explicitly
selected and saved. Unconfigured devices measure/display voltage but do not evaluate
battery alarms. Mode changes cancel prior alarm state and require fresh confirmation.
[Consumer configuration](../docs/configuration.md) stores settings in a new
CRC-protected NVS record; existing Wi-Fi/API/calibration keys are unchanged.
Periodic measurements and beeps do not save settings. Restore defaults excludes
credentials, keys, calibration and identity.

Short press shows fresh voltage for5s without a radio session solely for display.
A10s hold opens the five-minute portal. Connection failure on a configured device
never opens it. Manual and exceptional reports preserve the scheduled report phase.
The voltage frame uses the original 15 mA setting. Status frames use 5 mA per
LED and PWM 32 during setup and cold starts, including simultaneous Wi-Fi.
Verify the combined current and visibility on hardware. GPIO holds keep the
display, LED and piezo off during sleep.

Initial setup has a separate station-only window of 900 s after association.
An encrypted state subscription saves one independent NVS marker. A cold start
with saved Wi-Fi and a connected USB host retries setup until that marker exists.
Timer reports always keep the 6 s subscription limit. The long wait checks
supply every 30 s. The independent awake guard covers the applicable window
plus teardown. See [status codes and recovery](../docs/configuration.md#wi-fi-and-home-assistant).

Radio requires valid battery voltage>=10.4V except during USB-connected
setup. Local audible operation uses a separate conservative8V floor;
this is a design limit requiring bench qualification, not a measured minimum.
A failed sample does not pretend a new safe voltage; retained confirmed alarms
continue using the last valid supply indication, subject to the hardware supervisor.
Brownout/watchdog faults take a one-hour backoff rather than a rapid alarm/reset loop.

## Identity, settings and recovery

ESPHome's stable name and MAC suffix support multiple devices without conflicting
entity IDs. Native HA integration retains values after expected sleep, but receipt
metadata is not a robust UTC last-seen timestamp after HA restarts and does not
create an automatic age alarm.

The shared firmware image contains **no shared API key**. First boot generates an
individual key with hardware entropy before ADC/radio setup and stores it in NVS.
During the physically activated portal, use Show key to copy `/api-key`.
A failed durable-key creation fails closed rather than starting radio activity.

Normal USB recovery does not erase NVS. Wi-Fi, the API key and calibration remain.
`calibration.h` uses valid stored coefficients rather than replacing them with
public-image defaults. Only an explicit factory build with
`factory_write_calibration: true` may replace them; the public configuration is
false. No physical unit has been calibrated yet. Persistent numeric preference
IDs are intentionally unchanged by repository reorganization.

GPIO18/19 connect to the ESP32-C3 native USB Serial/JTAG interface. GPIO20/21
control the display power and bus, and are held LOW in sleep. The USB pins remain
owned by the USB peripheral rather than being driven as ordinary GPIOs. BOOT and
RESET provide ROM recovery even when the application is nonfunctional. There is
no OTA or USB-Improv function; Wi-Fi configuration stays in captive portal.

Host tests exercise actual component C++ with mocks. Real USB, GPIO timing, RF,
live HA, current, brownout and thermal behavior still require prototypes.
