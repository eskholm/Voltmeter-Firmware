#pragma once
using adc_cali_handle_t = void*;
inline int voltage_mv=1000;
inline int adc_cali_raw_to_voltage(void*,int,int* v) { *v=voltage_mv;return fail_stage==4?-1:0; }
