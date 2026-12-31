#include "components/vm_ble/ble_commands.h"
#include "bthome.h"
#include "settings_store.h"
#include <cassert>
#include <iostream>

using namespace voltmeter;

int main() {
  // Both full and reduced payloads stay inside a single legacy advertising frame.
  for (float ambient : {21.5f, NAN}) {
    auto packet = bthome_packet(0x1345678, 12.273f, ambient, 38.2f, true, false, false);
    auto frame = bthome_frame(packet);
    assert(frame.size() == packet.size() + 5 && frame.size() <= 31);
    assert(frame[0] == 2 && frame[1] == 1 && frame[2] == 6 &&
           frame[3] == packet.size() + 1 && frame[4] == 0x16);
    assert(std::equal(packet.begin(), packet.end(), frame.begin() + 5));
  }
  std::vector<uint8_t> oversized(27);
  oversized[0] = 0xd2; oversized[1] = 0xfc;
  assert(bthome_frame(oversized).empty() && bthome_frame({1, 2, 3}).empty());

  uint8_t phone[] = {1, 2, 3, 4, 5, 6}, other[] = {1, 2, 3, 4, 5, 7};
  BleSession session;
  assert(!session.can_write(phone, 5));
  assert(session.connect(phone, 5, 1000));
  assert(!session.connect(other, 6, 1000));
  assert(!session.can_write(phone, 5));
  assert(!session.authenticate(other, 2000, true));
  assert(!session.authenticate(phone, 2000, false));
  assert(session.expired(61000) && !session.authenticate(phone, 61000, true));
  assert(!session.can_write(phone, 5));
  session = {};
  assert(session.connect(phone, 5, 1000) && session.authenticate(phone, 60999, true));
  assert(session.can_write(phone, 5));
  assert(!session.can_write(other, 5) && !session.can_write(phone, 6));
  session = {};
  assert(!session.can_write(phone, 5));

  portal_service.save = save_settings;
  portal_service.trim = save_temperature_trim;
  portal_service.hardware = change_hardware;
  portal_service.radio = [](const std::string &name) {
    RadioMode mode;
    return parse_radio_mode(name, mode) && save_radio_mode(mode);
  };
  assert(ble_setting("mode=12") && settings.mode == 12);
  assert(ble_setting("report=30") && settings.report_minutes == 30);
  assert(ble_setting("audible=0") && settings.audible == 0);
  assert(ble_setting("warn12=12.10") && settings.warning12 == 12100);
  assert(ble_setting("crit12=10.60") && settings.critical12 == 10600);
  assert(ble_setting("warn24=24.20") && settings.warning24 == 24200);
  assert(ble_setting("crit24=21.20") && settings.critical24 == 21200);
  assert(ble_setting("trim=-1.5") && temperature_tenths == -15);
  assert(ble_setting("radio=Bluetooth") && ble_enabled() && !wifi_enabled());
  assert(ble_setting("dbm=-3") && hw[BLE_DBM] == -3);
  assert(ble_setting("interval=200") && hw[BLE_INTERVAL] == 200);
  assert(ble_setting("window=3000") && hw[BLE_DURATION] == 3000);
  const auto writes = esphome::setting_writes;
  for (const char *cmd : {"", "x", "=", "mode=0", "mode=12=", "mode=12\n", "trim=nan",
                          "report=", "report=-1", "report=65537", "report=31", "audible=2",
                          "warn12=11.30", "crit24=23", "trim=-10.1", "trim=1.31", "radio=wifi",
                          "interval=105", "interval=0", "window=6000", "dbm=-5", "dbm=-",
                          "credentials=password", "ota=yes", "defaults=1", "report=00000000000001"})
    assert(!ble_setting(cmd));
  assert(!ble_setting(std::string("report=60\0", 10)));
  assert(ble_setting("report=30"));  // No flash write on an unchanged value.
  assert(esphome::setting_writes == writes);
  esphome::save_fail = true;
  assert(!ble_setting("report=60") && settings.report_minutes == 30);
  assert(!ble_setting("dbm=6") && hw[BLE_DBM] == -3);
  std::cout << "PASS BLE packet, pairing deadline, peer binding, validated settings and persistence failures\n";
}
