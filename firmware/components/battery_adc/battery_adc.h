#pragma once
#include "esphome/core/component.h"
#include "esphome/components/sensor/sensor.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
namespace esphome::battery_adc {
class BatteryADC : public sensor::Sensor, public PollingComponent {
 public:
  void setup() override;
  void update() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
 protected:
  adc_oneshot_unit_handle_t unit_{nullptr};
  adc_cali_handle_t calibration_{nullptr};
};
}
