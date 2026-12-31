#pragma once
#include "portal_service.h"
#include "hardware_settings.h"
#include <vector>

namespace voltmeter {
// Preserve BTHome v2 service data byte for byte. One legacy AD frame, no scan response.
inline std::vector<uint8_t> bthome_frame(const std::vector<uint8_t> &data) {
  if (data.size() < 3 || data.size() > 26 || data[0] != 0xd2 || data[1] != 0xfc) return {};
  std::vector<uint8_t> frame{2, 0x01, 0x06, uint8_t(1 + data.size()), 0x16};
  frame.insert(frame.end(), data.begin(), data.end());
  return frame;
}

// Limit authorization to the link and address authenticated for this opening.
// The caller also checks the physical gate and the current ATT operation.
class BleSession {
  uint8_t address_[6]{};
  uint16_t connection_{};
  bool connected_{}, authenticated_{};
  uint64_t expires_{};
 public:
  bool connected() const { return connected_; }
  bool pending() const { return connected_ && !authenticated_; }
  bool expired(uint64_t now) const { return pending() && now >= expires_; }
  bool matches(const uint8_t *peer) const {
    return connected_ && !std::memcmp(address_, peer, sizeof(address_));
  }
  bool connect(const uint8_t *peer, uint16_t id, uint64_t now) {
    if (connected_) return false;
    connected_ = true;
    std::memcpy(address_, peer, sizeof(address_));
    connection_ = id;
    expires_ = now + 60000;
    return true;
  }
  bool authenticate(const uint8_t *peer, uint64_t now, bool secure) {
    authenticated_ = secure && pending() && !expired(now) && matches(peer);
    return authenticated_;
  }
  bool can_write(const uint8_t *peer, uint16_t id) const {
    return authenticated_ && id == connection_ && matches(peer);
  }
};

// Only accept a single ordinary ATT Write Request, including on larger MTUs.
// Never expose credentials, factory calibration, reset or OTA over this service.
inline bool ble_setting(const std::string &text) {
  const size_t split = text.find('=');
  if (text.size() > 20 || split == std::string::npos || split + 1 == text.size() ||
      text.find('\0') != std::string::npos) return false;
  const auto key = text.substr(0, split);
  const auto value = text.substr(split + 1);
  auto next = settings;
  if (key == "dbm" || key == "interval" || key == "window") {
    const auto key_id = key == "dbm" ? BLE_DBM : key == "interval" ? BLE_INTERVAL : BLE_DURATION;
    const unsigned start = value.front() == '-' ? 1 : 0;
    if (value.size() <= start || value.size() > 5 ||
        value.find_first_not_of("0123456789", start) != std::string::npos) return false;
    const int n = std::strtol(value.c_str(), nullptr, 10);
    const auto &spec = controls[key_id];
    return n >= spec.min && n <= spec.max && (n - spec.min) % spec.step == 0 &&
           portal_service.hardware && portal_service.hardware(key_id, n);
  } else if (key == "radio") {
    return (value == "Wi-Fi" || value == "Bluetooth" || value == "Both") &&
           portal_service.radio && portal_service.radio(value);
  } else if (key == "trim") {
    const bool negative = value[0] == '-';
    uint16_t magnitude{};
    if (!parse_voltage(value.substr(negative ? 1 : 0), magnitude) ||
        magnitude > 10000 || magnitude % 100 != 0) return false;
    return portal_service.trim && portal_service.trim((negative ? -1.f : 1.f) * magnitude / 1000.f);
  } else if (key == "mode") {
    if (value != "12" && value != "24") return false;
    next.mode = value == "12" ? 12 : 24;
  } else if (key == "report") {
    if (value.size() > 4 || value.find_first_not_of("0123456789") != std::string::npos) return false;
    next.report_minutes = std::strtoul(value.c_str(), nullptr, 10);
  } else if (key == "audible") {
    if (value != "0" && value != "1") return false;
    next.audible = value == "1";
  } else {
    uint16_t mv{};
    if (!parse_voltage(value, mv)) return false;
    if (key == "warn12") next.warning12 = mv;
    else if (key == "crit12") next.critical12 = mv;
    else if (key == "warn24") next.warning24 = mv;
    else if (key == "crit24") next.critical24 = mv;
    else return false;
  }
  return valid_settings(next) && portal_service.save && portal_service.save(next);
}
}
