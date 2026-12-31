#include "battery_adc.h"
#include <cmath>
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
void BatteryADC::update() {
  if (is_failed() || !unit_ || !calibration_) { publish_state(NAN); return; }
  float total = 0;
  for (int i = 0; i < 16; ++i) {
    int raw = 0, mv = 0;
    if (adc_oneshot_read(unit_, ADC_CHANNEL_0, &raw) != ESP_OK || raw <= 0 || raw >= 4095 ||
        adc_cali_raw_to_voltage(calibration_, raw, &mv) != ESP_OK || mv <= 0 || mv > 1050) {
      publish_state(NAN); return;
    }
    total += mv;
  }
  publish_state(total / 16000.0f);
}
}
