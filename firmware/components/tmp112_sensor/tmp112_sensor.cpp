#include "tmp112_sensor.h"
#include "esphome/core/log.h"
#include "esphome/core/hal.h"
#include "esp_attr.h"
#include "esp_system.h"
#include <sys/time.h>
#include <cmath>
namespace esphome::tmp112_sensor {
static const char *const TAG = "tmp112_sensor";
namespace {
enum class Arm : uint8_t { OFF, FAILED, ARMED };
enum class Alert : uint8_t { OFF, CLEAR, UNKNOWN, HIGH };
struct SleepRecord {
  int64_t started_ms;
  uint16_t high, low;
  Arm arm;
  Alert pending;
};
RTC_DATA_ATTR static SleepRecord record{};
}  // namespace

int64_t TMP112Sensor::now_ms_() const {
  timeval tv{};
  if (gettimeofday(&tv, nullptr) != 0) return -1;
  return static_cast<int64_t>(tv.tv_sec) * 1000 + tv.tv_usec / 1000;
}

bool TMP112Sensor::arm_sleep_monitor(bool enabled, float high_c) {
  record.arm = Arm::OFF;
  if (!enabled) return this->shutdown_ok_;
  record.arm = Arm::FAILED;
  if (this->is_failed() || this->pending_ || !this->shutdown_ok_ ||
      !std::isfinite(high_c) || high_c < -38 || high_c > 125) return false;
  const int steps = static_cast<int>(std::lround(high_c * 16));
  record.high = static_cast<uint16_t>(steps * 16);
  record.low = static_cast<uint16_t>((steps - protocol::HYSTERESIS_STEPS) * 16);
  uint16_t high, low;
  if (!this->write_byte_16(protocol::HIGH_LIMIT, record.high) ||
      !this->write_byte_16(protocol::LOW_LIMIT, record.low) ||
      !this->read_byte_16(protocol::HIGH_LIMIT, &high) || high != record.high ||
      !this->read_byte_16(protocol::LOW_LIMIT, &low) || low != record.low) return false;
  this->shutdown_ok_ = false;
  if (!this->write_byte_16(protocol::CONFIGURATION, protocol::MONITOR)) {
    this->command_shutdown_();
    return false;
  }
  // Any register read can clear the latch. Verify the mode *after* ARA on wake.
  record.started_ms = this->now_ms_();
  record.arm = Arm::ARMED;
  return true;
}

void TMP112Sensor::capture_sleep_alert_() {
  if (esp_reset_reason() != ESP_RST_DEEPSLEEP) record = {};
  Alert result = record.arm == Arm::OFF ? Alert::OFF : Alert::UNKNOWN;
  if (record.arm == Arm::ARMED) {
    // The ALERT pin is not routed. ARA must be the first TMP112 operation on wake.
    uint8_t response = 0;
    const auto rc = this->bus_->read(protocol::ALERT_RESPONSE, &response, 1);
    uint16_t config, high, low, raw;
    const bool retained = this->read_byte_16(protocol::CONFIGURATION, &config) &&
        (config & protocol::CONFIG_MASK) == protocol::MONITOR &&
        this->read_byte_16(protocol::HIGH_LIMIT, &high) && high == record.high &&
        this->read_byte_16(protocol::LOW_LIMIT, &low) && low == record.low;
    if (retained && rc == i2c::ERROR_OK && response == ((this->address_ << 1) | 1)) {
      result = Alert::HIGH;
    } else if (retained && rc == i2c::ERROR_NOT_ACKNOWLEDGED && (config & protocol::AL) &&
               record.started_ms >= 0 && this->now_ms_() - record.started_ms >= protocol::SAMPLE_GUARD_MS &&
               this->read_byte_16(protocol::TEMPERATURE, &raw) && protocol::valid_temperature(raw) &&
               protocol::temperature_c(raw) < protocol::temperature_c(high)) {
      // No responder is expected without an alert. Never interpret an I/O failure,
      // short sleep, low-limit response or ambiguous comparator state as clear.
      result = Alert::CLEAR;
    }
  }
  record.arm = Arm::OFF;
  // Some wakes have no HA client. Keep high events and gaps until publication.
  if (result > record.pending) record.pending = result;
  switch (record.pending) {
    case Alert::HIGH: this->sleep_status_ = "High"; break;
    case Alert::UNKNOWN: this->sleep_status_ = "Unknown"; break;
    case Alert::CLEAR: this->sleep_status_ = "Clear"; break;
    default: this->sleep_status_ = "Off"; break;
  }
}

void TMP112Sensor::clear_sleep_alert() {
  record.pending = Alert::OFF;  // Keep the published status stable for this wake.
}

bool TMP112Sensor::command_shutdown_() {
  this->shutdown_ok_ = false;
  if (!this->write_byte_16(protocol::CONFIGURATION, protocol::SHUTDOWN)) return false;
  uint16_t config;
  this->shutdown_ok_ = this->read_byte_16(protocol::CONFIGURATION, &config) && protocol::shutdown_verified(config);
  return this->shutdown_ok_;
}
void TMP112Sensor::setup() {
  this->capture_sleep_alert_();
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
  ESP_LOGCONFIG(TAG, "TMP112 12-bit one-shot, previous sleep monitor: %s", this->sleep_alert_status());
  LOG_I2C_DEVICE(this);
  LOG_SENSOR("", "Temperature", this);
}
}  // namespace esphome::tmp112_sensor
