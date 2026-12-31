#pragma once
#include "esphome/core/component.h"
#include "esphome/components/i2c/i2c.h"
#include "esphome/components/sensor/sensor.h"
#include "tmp112_protocol.h"
namespace esphome::tmp112_sensor {
class TMP112Sensor : public PollingComponent, public sensor::Sensor, public i2c::I2CDevice {
 public:
  void setup() override;
  void dump_config() override;
  void update() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  bool is_pending() const { return this->pending_; }
  bool is_shutdown_verified() const { return this->shutdown_ok_; }
  void ensure_shutdown();
  // Call last, after ensure_shutdown(). high_c is the uncorrected sensor threshold.
  bool arm_sleep_monitor(bool enabled, float high_c);
  const char *sleep_alert_status() const { return this->sleep_status_; }
  void clear_sleep_alert();
 protected:
  void capture_sleep_alert_();
  virtual int64_t now_ms_() const;
  const char *sleep_status_{"Off"};
  bool command_shutdown_();
  void read_conversion_();
  void finish_(bool valid, uint16_t raw = 0);
  bool pending_{false};
  bool shutdown_ok_{false};
  uint32_t started_{0};
};
}  // namespace esphome::tmp112_sensor
