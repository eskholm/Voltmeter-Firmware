#pragma once
#include <cmath>
#include <cstdint>
#include "consumer_settings.h"
namespace voltmeter {
struct PolicyState {
  bool low{false}, critical{false};
  uint8_t low_samples{0}, critical_samples{0};
  uint8_t nominal{0};
};
inline float median_voltage(float a,float b,float c) {
  if(!std::isfinite(a)||!std::isfinite(b)||!std::isfinite(c))return NAN;
  return a>b ? (b>c ? b : (a>c ? c : a)) : (a>c ? a : (b>c ? c : b));
}
inline bool supply_allows_transmit(float measured) {
  return std::isfinite(measured) && measured >= 10.4f;
}
struct Decision { bool valid; bool transmit; bool low; bool critical; bool alarm; };
inline Decision decide(float measured, float nominal, PolicyState &s, const UserSettings &cfg=settings) {
  const bool valid=std::isfinite(measured)&&measured>=5&&measured<=40;
  if(nominal==0){s={};return {valid,valid&&supply_allows_transmit(measured),false,false,false};}
  if ((nominal!=12 && nominal!=24) || !valid)
    return {false,false,s.low,s.critical,false};
  if (s.nominal!=static_cast<uint8_t>(nominal)) { s={}; s.nominal=nominal; }
  const float k=nominal/12;
  const float warn=(nominal==24?cfg.warning24:cfg.warning12)/1000.0f;
  const float critical=(nominal==24?cfg.critical24:cfg.critical12)/1000.0f;
  if (measured<=warn) { if(s.low_samples<2)++s.low_samples; if(s.low_samples>=2)s.low=true; }
  else {s.low_samples=0;if(measured>=warn+0.4f*k)s.low=false;}
  if (measured<=critical) { if(s.critical_samples<2)++s.critical_samples;if(s.critical_samples>=2)s.critical=true; }
  else {s.critical_samples=0;if(measured>=critical+0.7f*k)s.critical=false;}
  bool tx=supply_allows_transmit(measured); // Hardware floor, not an arbitrary low-battery report suppression.
  return {true,tx,s.low,s.critical,s.low||s.critical};
}
}
