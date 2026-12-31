#pragma once
struct adc_cali_curve_fitting_config_t { int unit_id; int chan; int atten; int bitwidth; };
inline int adc_cali_create_scheme_curve_fitting(const adc_cali_curve_fitting_config_t*,void** p) { *p=(void*)1;return fail_stage==3?-1:0; }
