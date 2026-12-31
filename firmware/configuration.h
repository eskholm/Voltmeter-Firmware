#pragma once
#include "esp_attr.h"
#include "esphome/core/preferences.h"
#include "esphome/core/helpers.h"
#include "esphome/components/wifi/wifi_component.h"
#include <cstring>
// ESPHome 2026.10.1 no-compiled-STA preference key; covered by source contract.
static inline bool voltmeter_has_saved_wifi() {
  esphome::wifi::SavedWifiSettings saved{};
  auto pref = esphome::global_preferences->make_preference<esphome::wifi::SavedWifiSettings>(88491487UL, true);
  return pref.load(&saved) && saved.ssid[0] != '\0' &&
         std::memchr(saved.ssid, '\0', sizeof(saved.ssid)) != nullptr &&
         std::memchr(saved.password, '\0', sizeof(saved.password)) != nullptr;
}
RTC_DATA_ATTR static bool voltmeter_initial_portal_attempted = false;
static inline void voltmeter_begin_configuration() {
  auto *wifi = esphome::wifi::global_wifi_component;
  wifi->disable();
  wifi->clear_sta();  // Select the stable no-compiled-STA preference key on every start.
  wifi->set_ap_timeout(1);
  wifi->enable();
  if (wifi->has_sta()) {
    // RAM-only override. Existing flash credentials and calibration remain intact.
    // No protected/private WiFi API or unsafe subclass cast is required.
    esphome::wifi::WiFiAP temporary;
    temporary.set_ssid("_VM-setup-" + esphome::get_mac_address());
    temporary.set_password("temporary-unconnectable-network");
    wifi->set_sta(temporary);
    wifi->start_connecting(temporary);
  }
}
