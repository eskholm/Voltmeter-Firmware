#include "tmp112_sensor.h"
#include "esphome/core/log.h"
#include "esphome/core/hal.h"
#include <cmath>
namespace esphome::tmp112_sensor {
static const char *const TAG = "tmp112_sensor";
bool TMP112Sensor::command_shutdown_() {
  this->shutdown_ok_ = false;
  if (!this->write_byte_16(protocol::CONFIGURATION, protocol::SHUTDOWN)) return false;
  uint16_t config;
  this->shutdown_ok_ = this->read_byte_16(protocol::CONFIGURATION, &config) && protocol::shutdown_verified(config);
  return this->shutdown_ok_;
}
void TMP112Sensor::setup() {
  if (!this->command_shutdown_()) {
    ESP_LOGW(TAG, "Initial shutdown not verified");
    this->status_set_warning();
  }
}
void TMP112Sensor::update() {
  if (this->is_failed() || this->pending_) return;
  this->publish_state(NAN);  // Invalidate the previous sample before every fresh transaction.
  this->shutdown_ok_ = false;
  if (!this->write_byte_16(protocol::CONFIGURATION, protocol::ONE_SHOT)) {
    this->finish_(false);
    return;
  }
  this->pending_ = true;
  this->started_ = millis();
  this->set_timeout("conversion", protocol::FIRST_READ_MS, [this]() { this->read_conversion_(); });
}
void TMP112Sensor::read_conversion_() {
  uint16_t config;
  if (!this->read_byte_16(protocol::CONFIGURATION, &config)) { this->finish_(false); return; }
  if (!(config & protocol::COMPLETE)) {
    if (millis() - this->started_ >= protocol::DEADLINE_MS) { this->finish_(false); return; }
    this->set_timeout("conversion", 10, [this]() { this->read_conversion_(); });
    return;
  }
  uint16_t raw;
  if (!this->read_byte_16(protocol::TEMPERATURE, &raw)) { this->finish_(false); return; }
  this->finish_(protocol::valid_temperature(raw), raw);
}
void TMP112Sensor::finish_(bool valid, uint16_t raw) {
  this->pending_ = false;
  this->cancel_timeout("conversion");
  // A one-shot automatically returns to shutdown; explicitly verify it as well.
  const bool shutdown = this->command_shutdown_();
  if (valid && shutdown) {
    this->publish_state(protocol::temperature_c(raw));
    this->status_clear_warning();
  } else {
    this->publish_state(NAN);  // Never silently reuse the previous value.
    this->status_set_warning();
    ESP_LOGW(TAG, "Temperature transaction or shutdown verification failed");
  }
}
void TMP112Sensor::ensure_shutdown() {
  if (this->is_failed()) return;  // Do not access a failed bus device.
  const bool aborted = this->pending_;
  this->pending_ = false;
  this->cancel_timeout("conversion");
  if (!this->command_shutdown_() || aborted) {
    this->publish_state(NAN);
    this->status_set_warning();
  }
}
void TMP112Sensor::dump_config() {
  ESP_LOGCONFIG(TAG, "TMP112 one-shot, 12-bit, shutdown between measurements");
  LOG_I2C_DEVICE(this);
  LOG_SENSOR("", "Temperature", this);
}
}  // namespace esphome::tmp112_sensor
