#pragma once
#include <cmath>
#include <cstdint>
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
  // One window covers the same three 16-sample batches as the voltage median.
  void begin_diagnostics();
  // Evidence of a low divider input only. The PCB has no VBUS sense pin.
  bool input_near_zero() const { return near_zero_count_ == WINDOW_SIZE; }
  float raw_mean() const { return count_ == WINDOW_SIZE ? float(sum_) / WINDOW_SIZE : NAN; }
  float raw_min() const { return count_ == WINDOW_SIZE ? minimum_ : NAN; }
  float raw_max() const { return count_ == WINDOW_SIZE ? maximum_ : NAN; }
  float raw_span() const { return count_ == WINDOW_SIZE ? maximum_ - minimum_ : NAN; }
  float raw_sd() const;
  float get_setup_priority() const override { return setup_priority::DATA; }
 protected:
  adc_oneshot_unit_handle_t unit_{nullptr};
  adc_cali_handle_t calibration_{nullptr};
 private:
  static constexpr int WINDOW_SIZE = 3 * 16;
  static constexpr int NEAR_ZERO_MV = 40;  // ~1.72 V at J1 before board gain/offset.
  int near_zero_count_{-1};
  int count_{-1};  // Disabled until begin_diagnostics(), or after any invalid reading.
  int minimum_{4095}, maximum_{0};
  uint32_t sum_{0}, sum_squares_{0};  // 48 * 4094^2 fits in 32 bits.
};
}
