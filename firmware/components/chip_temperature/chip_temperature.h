#pragma once
#include "esphome/core/component.h"
#include "esphome/components/sensor/sensor.h"
#include "driver/temperature_sensor.h"
namespace esphome::chip_temperature {
class ChipTemperature : public PollingComponent, public sensor::Sensor {
 public:
  void update() override;
  void dump_config() override;
  void on_shutdown() override { this->ensure_shutdown(); }
  float get_setup_priority() const override { return setup_priority::DATA; }
  bool is_pending() const { return this->pending_; }
  bool is_shutdown_verified() const { return this->handle_ == nullptr; }
  void ensure_shutdown();
 protected:
  bool release_();
  temperature_sensor_handle_t handle_{nullptr};
  bool enabled_{false};
  bool pending_{false};
};
}  // namespace esphome::chip_temperature
