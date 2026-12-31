#include "chip_temperature.h"
#include "esphome/core/log.h"
#include <cmath>
namespace esphome::chip_temperature {
static const char *const TAG = "chip_temperature";
bool ChipTemperature::release_() {
  if (this->handle_ == nullptr) return true;
  if (this->enabled_) {
    if (temperature_sensor_disable(this->handle_) != ESP_OK) return false;
    this->enabled_ = false;
  }
  // On ESP32-C3, uninstall releases the actual sensor power/clock claim.
  // Retain the handle after an error so the normal stop hook can retry cleanup.
  if (temperature_sensor_uninstall(this->handle_) != ESP_OK) return false;
  this->handle_ = nullptr;
  return true;
}
void ChipTemperature::update() {
  if (this->pending_) return;
  this->publish_state(NAN);  // A failed new reading must never reuse an old one.
  if (!this->release_()) { this->status_set_warning(); return; }
  this->pending_ = true;
  float temperature = NAN;
  // This is a supported initial DAC range. The pinned ESP-IDF5.5.6 driver
  // automatically changes DAC ranges and validates its global -40..125C range.
  const temperature_sensor_config_t config = TEMPERATURE_SENSOR_CONFIG_DEFAULT(-10, 80);
  bool valid = temperature_sensor_install(&config, &this->handle_) == ESP_OK;
  if (valid) {
    valid = temperature_sensor_enable(this->handle_) == ESP_OK;
    this->enabled_ = valid;
  }
  if (valid) {
    valid = temperature_sensor_get_celsius(this->handle_, &temperature) == ESP_OK &&
            std::isfinite(temperature) && temperature >= -40.0f && temperature <= 125.0f;
  }
  const bool released = this->release_();
  this->pending_ = false;
  if (valid && released) {
    this->publish_state(temperature);
    this->status_clear_warning();
  } else {
    this->publish_state(NAN);
    this->status_set_warning();
    ESP_LOGW(TAG, "Chip temperature unavailable or peripheral cleanup failed");
  }
}
void ChipTemperature::ensure_shutdown() {
  if (!this->release_()) {
    this->publish_state(NAN);
    this->status_set_warning();
  }
}
void ChipTemperature::dump_config() {
  ESP_LOGCONFIG(TAG, "ESP32 chip temperature: on-demand diagnostic; not ambient temperature");
  LOG_SENSOR("", "ESP32 chip temperature", this);
}
}  // namespace esphome::chip_temperature
