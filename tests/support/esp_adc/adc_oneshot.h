#pragma once
using esp_err_t = int;
constexpr int ESP_OK=0, ADC_UNIT_1=1, ADC_ULP_MODE_DISABLE=0, ADC_ATTEN_DB_6=6, ADC_ATTEN_DB_2_5=1, ADC_ATTEN_DB_0=0, ADC_ATTEN_DB_12=12, ADC_BITWIDTH_DEFAULT=12, ADC_CHANNEL_0=0;
using adc_oneshot_unit_handle_t = void*;
struct adc_oneshot_unit_init_cfg_t { int unit_id; int ulp_mode; };
struct adc_oneshot_chan_cfg_t { int atten; int bitwidth; };
inline int fail_stage=0, raw_value=1234, read_index=0, fail_read_index=-1;
inline int adc_oneshot_new_unit(const adc_oneshot_unit_init_cfg_t*,void** p) { *p=(void*)1;return fail_stage==1?-1:0; }
inline int adc_oneshot_config_channel(void*,int,const adc_oneshot_chan_cfg_t*) { return fail_stage==2?-1:0; }
inline int adc_oneshot_read(void*,int,int* raw) { *raw=raw_value;return read_index++==fail_read_index?-1:0; }
