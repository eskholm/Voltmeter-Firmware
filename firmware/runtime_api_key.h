#pragma once
#include "esphome/core/preferences.h"
#include "esphome/core/alloc_helpers.h"
#include "esphome/components/api/api_server.h"
#include "bootloader_random.h"
#include "esp_random.h"
#include <array>
#include <string>
// A public firmware image must not embed a shared API secret. The stable key is
// generated on first boot and retained in NVS. The bootloader entropy source is
// enabled only before ADC measurements/radio start, then immediately disabled.
namespace voltmeter {
struct DeviceKey { std::array<uint8_t,32> bytes; };
inline bool read_device_key(DeviceKey &key) {
  auto pref=esphome::global_preferences->make_preference<DeviceKey>(0x5630334bUL,true);
  if (!pref.load(&key)) return false;
  uint8_t any=0;for(auto b:key.bytes) any|=b;
  return any!=0;
}
inline bool ensure_device_key() {
  DeviceKey key{};
  if (!read_device_key(key)) {
    bootloader_random_enable();esp_fill_random(key.bytes.data(),key.bytes.size());bootloader_random_disable();
    auto pref=esphome::global_preferences->make_preference<DeviceKey>(0x5630334bUL,true);
    if (!pref.save(&key) || !esphome::global_preferences->sync()) return false;
  }
  return true;
}
inline bool initialize_device_key() {
  DeviceKey key{};
  if (!read_device_key(key)) return false;
  // APIServer copies this key into its runtime-owned saved context. No pointer
  // to a stack buffer is retained, and there is no unencrypted normal API mode.
  return esphome::api::global_api_server->save_noise_psk(key.bytes,true);
}
inline std::string device_key_base64() {
  DeviceKey key{};
  if (!read_device_key(key)) return "UNAVAILABLE";
  return esphome::base64_encode(key.bytes.data(),key.bytes.size());
}
}
