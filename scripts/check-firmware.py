#!/usr/bin/python3
"""Integration contracts supplement actual-source C++ tests; no RF timing claims."""
from pathlib import Path
import re,hashlib,json
from project import ROOT as r,BUILD,SOURCE
f=r/'firmware';y=(f/'voltmeter.yaml').read_text()
for token in ['physical_button','consumer.begin','consumer.tick','measure','42.948614232210','wifi_radio','sleep_duration: 60min','deep_sleep']:
 assert token in y,token
assert 'number: GPIO4' not in y and 'id: mode_24v' not in y
runtime=(f/'consumer_runtime.h').read_text();policy=(f/'consumer_policy.h').read_text()
for token in ['12000','6000','now-network_at_>=250','portal_end_=now+300000','voltmeter_configuration_guard','voltmeter_begin_configuration','temperature_start','io.isolate(false)','supply_allows_transmit','usb_connected','isfinite','sound_tick']:
 assert token in runtime,token
assert runtime.index('io.temperature_start();')<runtime.index('void start_network(')
assert 'CONFIRM_MS=10000' in policy and 'MONITOR_MS=25000' in policy and 'MEASURE_MS=1800000' in policy
assert 'state==Alarm::CRITICAL?3000:5000' in policy and 'elapsed<150' in policy and 'elapsed>=300' in policy
assert 'io.beep(false)' in runtime and 'settings.audible' in runtime
assert 'gpio_get_level(GPIO_NUM_4)' not in runtime and 'mode_name' in runtime
for entity in ['monitoring_configured','mode_consistency']:assert 'id: '+entity in y
settings_code=(f/'consumer_settings.h').read_text();store_code=(f/'settings_store.h').read_text()
assert 'uint8_t mode{0}' in settings_code and 'version{2}' in settings_code and 'LegacySettingsRecord' in store_code
assert 'SETTINGS_KEY=0x564d5354UL' in store_code
assert not re.search(r'^web_server:|^improv_serial:',y,re.M)
c=(f/'components/captive_portal/__init__.py').read_text();assert 'ota.web_server' not in c
cp=(f/'components/captive_portal/captive_portal.cpp').read_text();assert '/update' not in cp
for pin,word in [(20,'DISPLAY'),(21,'OE')]:assert f'GPIO_NUM_{pin}' in (f/'sleep_pins.h').read_text()
assert 'ADC_ATTEN_DB_2_5' in (f/'components/battery_adc/battery_adc.cpp').read_text()
a=(f/'awake_guard.h').read_text();assert '40000000' in a and '310000000' in a
conf=(f/'configuration.h').read_text();assert '88491487' in conf and 'save(' not in conf
# The pinned upstream implementation selects its NVS key at start(), before
# loading saved STA. RAM STA must be clear before every enable to retain88491487.
wifi_source=(BUILD/'src/esphome/components/wifi/wifi_component.cpp').read_text()
assert 'this->has_sta() ? App.get_config_version_hash() : 88491487UL' in wifi_source
assert runtime.index('wifi->clear_sta();wifi->enable();')>runtime.index('void start_network(')
assert 'wifi->clear_sta();' in conf and conf.index('wifi->clear_sta();')<conf.index('wifi->enable();')
# Only the calibrated median drives alarms. Raw statistics are separate diagnostics.
assert 'on_value:' not in y[y.index('    id: calibrated_battery_adc'):y.index('    id: battery_voltage')]
assert 'apply_calibration(id(calibrated_battery_adc).state' in y
# No open OTA listener: only HTTPS pull and the existing gated LAN upload.
build=BUILD;assert build.exists()
assert (build/'src/esphome/components/http_request/ota').exists()
assert not (build/'src/esphome/components/esphome/ota').exists()
assert 'platform: http_request' in y and 'platform: voltmeter_update' in y
assert 'platform: esphome' not in y and 'platform: web_server' not in y
assert 'CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y' in (build/'sdkconfig.voltmeter').read_text()
assert '#define USE_OTA_ROLLBACK' in (build/'src/esphome/core/defines.h').read_text()
assert 'esp_ota_mark_app_valid_cancel_rollback' in cp and 'portal_service.display_code' in cp
assert 'manual_end_<at+190000' in runtime and 'code_used_' in runtime
sdk=(build/'sdkconfig.voltmeter').read_text()
for option in ['CONFIG_ESP_BROWNOUT_DET=y','CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ=80','CONFIG_ESP_TASK_WDT_TIMEOUT_S=10','CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y']:assert option in sdk,option
assert 'homeassistant.event' not in y and 'temperature_qualified' not in y and 'mark_heat' not in y
assert 'platform: tmp112_sensor'in y and'id: ambient_temperature'in y
assert 'id(ambient_temperature).update();'in y and'id(ambient_temperature).ensure_shutdown();'in y
assert 'id: esp32_chip_temperature' in y and 'name: ESP32 chip temperature' in y
assert 'id: chip_temperature_valid' in y and 'name: Chip temperature valid' in y
chip=(f/'components/chip_temperature/chip_temperature.cpp').read_text()
for token in ['TEMPERATURE_SENSOR_CONFIG_DEFAULT(-10, 80)','temperature_sensor_install','temperature_sensor_enable','temperature_sensor_get_celsius','temperature_sensor_disable','temperature_sensor_uninstall','publish_state(NAN)','std::isfinite']:
 assert token in chip,token
assert chip.index('this->publish_state(NAN)')<chip.index('temperature_sensor_install')
assert 'temperature_sensor_uninstall' in chip[chip.index('bool ChipTemperature::release_'):chip.index('void ChipTemperature::update')]

assert 'critical_hours' not in (f/'battery_policy.h').read_text()
generated=(build/'src/main.cpp').read_text()
assert 'set_power_save_mode(wifi::WIFI_POWER_SAVE_LIGHT)' in generated
assert '#define USE_WIFI_RUNTIME_POWER_SAVE' in (build/'src/esphome/core/defines.h').read_text()
assert 'voltmeter-XXXXXX' in generated and 'Voltmeter XXXXXX' in generated
assert '#define USE_DEEP_SLEEP' in (build/'src/esphome/core/defines.h').read_text()
for opt in ['CONFIG_PM_ENABLE=y','CONFIG_FREERTOS_USE_TICKLESS_IDLE=y','CONFIG_BT_GATTS_ENABLE=y']:
 assert opt in sdk, opt
assert '#define ESPHOME_ESP32_BLE_GATTS_EVENT_HANDLER_COUNT 1' in (build/'src/esphome/core/defines.h').read_text()
assert 'driver_segments' in (f/'components/display_hourly/display_hourly.h').read_text()
log=(r/'docs/verification/firmware-compile.log').read_text();assert 'Successfully compiled program.' in log
assert '5.5.6' in log, 'Unexpected ESP-IDF version'
hashes={str(p.relative_to(f)):hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(f.rglob('*')) if p.is_file() and p.suffix in ['.h','.cpp','.py','.yaml'] and p.name!='secrets.yaml'}
for p in f.rglob('*'):
 if p.is_file() and str(p.relative_to(f)) in hashes:assert p.read_bytes()==(SOURCE/p.relative_to(f)).read_bytes(),p
out=r/'docs/verification';(out/'firmware-build.json').write_text(json.dumps({'status':'ESPHome compile PASS; no hardware flashed','build_info':re.findall(r'INFO Build Info:.*',log),'source_sha256':hashes,'OTA_handler_compiled':True,'HTTPS_pull_OTA_compiled':True,'native_brownout_detection_enabled':True,'CPU_MHz':80,'task_watchdog_s':10,'individual_runtime_API_key':False},indent=2)+'\n')
print('PASS firmware integration contracts, exact compiled source copy and gated LAN OTA; live AP/HA/RTC/GPIO timing requires prototype.')
