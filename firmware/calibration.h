#pragma once
#include "esphome/core/preferences.h"
#include <cmath>
#include <cstdint>
namespace voltmeter {
struct Calibration {uint32_t magic{};float gain{1.0f};float offset{};};
inline Calibration calibration;
inline bool calibration_valid(const Calibration &c) {
  return c.magic==0x564d4341UL && std::isfinite(c.gain) && c.gain>=.5f && c.gain<=1.5f && std::isfinite(c.offset) && std::fabs(c.offset)<=5;
}
inline bool initialize_calibration(float factory_gain,float factory_offset,bool replace=false) {
  auto pref=esphome::global_preferences->make_preference<Calibration>(0x56303343UL,true);
  Calibration stored{};
  const bool valid=pref.load(&stored) && calibration_valid(stored);
  if(valid && (!replace || (stored.gain==factory_gain && stored.offset==factory_offset))){calibration=stored;return true;}
  Calibration first{0x564d4341UL,factory_gain,factory_offset};
  if(!calibration_valid(first) || !pref.save(&first) || !esphome::global_preferences->sync())return false;
  calibration=first;return true;
}
inline float apply_calibration(float voltage) {
  return calibration_valid(calibration) && std::isfinite(voltage) ? voltage*calibration.gain+calibration.offset : NAN;
}
}
