#include "battery_adc.h"
namespace esphome::battery_adc {
void BatteryADC::setup() {
  adc_oneshot_unit_init_cfg_t unit{};
  unit.unit_id = ADC_UNIT_1;
  unit.ulp_mode = ADC_ULP_MODE_DISABLE;
  if (adc_oneshot_new_unit(&unit, &unit_) != ESP_OK) { mark_failed(); return; }
  adc_oneshot_chan_cfg_t channel{};
  channel.atten = ADC_ATTEN_DB_2_5;
  channel.bitwidth = ADC_BITWIDTH_DEFAULT;
  if (adc_oneshot_config_channel(unit_, ADC_CHANNEL_0, &channel) != ESP_OK) { mark_failed(); return; }
  adc_cali_curve_fitting_config_t cal{};
  cal.unit_id = ADC_UNIT_1;
  cal.chan = ADC_CHANNEL_0;
  cal.atten = ADC_ATTEN_DB_2_5;
  cal.bitwidth = ADC_BITWIDTH_DEFAULT;
  if (adc_cali_create_scheme_curve_fitting(&cal, &calibration_) != ESP_OK) mark_failed();
}
void BatteryADC::begin_diagnostics() {
  count_ = near_zero_count_ = 0;
  minimum_ = 4095;
  maximum_ = 0;
  sum_ = sum_squares_ = 0;
}
float BatteryADC::raw_sd() const {
  if (count_ != WINDOW_SIZE) return NAN;
  // Population SD. Do the subtraction exactly before converting to float.
  const uint64_t numerator = uint64_t(WINDOW_SIZE) * sum_squares_ - uint64_t(sum_) * sum_;
  return std::sqrt(static_cast<float>(numerator)) / WINDOW_SIZE;
}
void BatteryADC::update() {
  if (count_ == WINDOW_SIZE) count_ = -1;
  if (near_zero_count_ == WINDOW_SIZE) near_zero_count_ = -1;
  if (is_failed() || !unit_ || !calibration_) { count_ = near_zero_count_ = -1; publish_state(NAN); return; }
  float total = 0;
  bool valid = true;
  for (int i = 0; i < 16; ++i) {
    int raw = 0, mv = 0;
    if (adc_oneshot_read(unit_, ADC_CHANNEL_0, &raw) != ESP_OK || raw < 0 || raw >= 4095 ||
        adc_cali_raw_to_voltage(calibration_, raw, &mv) != ESP_OK || mv < 0 || mv > 1050) {
      count_ = near_zero_count_ = -1;
      publish_state(NAN); return;
    }
    // Require all 48 IDF conversions in range. A valid zero code can help
    // identify an open input but invalidates the voltage and raw statistics.
    if (mv > NEAR_ZERO_MV) near_zero_count_ = -1;
    else if (near_zero_count_ >= 0) ++near_zero_count_;
    if (raw == 0 || mv == 0) { count_ = -1; valid = false; }
    if (count_ >= 0) {
      if (raw < minimum_) minimum_ = raw;
      if (raw > maximum_) maximum_ = raw;
      sum_ += raw;
      sum_squares_ += raw * raw;
      ++count_;
    }
    total += mv;
  }
  publish_state(valid ? total / 16000.0f : NAN);
}
}
