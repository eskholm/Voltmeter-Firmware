#pragma once
#include "esphome/core/preferences.h"
#include <cmath>
#include <cstdint>
#include <string>

namespace voltmeter {
// Order is part of the persisted format. Allocate a new key for schema changes.
enum Control : unsigned {
  BRIGHTNESS, SEGMENT_MA, PAGE_SECONDS, LED_PCT, LED_STYLE, TONE_HZ, PULSE_STYLE, WIFI_DBM, WIFI_PS, CPU_MODE, BLE_DBM, BLE_INTERVAL, BLE_DURATION, SLEEP_WATCH, HIGH_DEG, SLEEP_UA, AWAKE_UA, WIFI_UA, BLE_UA, DISPLAY_UA, BUZZER_UA, CONTROL_COUNT
};
struct ControlSpec {
  const char *label;
  int min, max, step, initial;
  const char *choices[3];
};
inline constexpr ControlSpec controls[] = {
  {"Display brightness (%)",1,100,1,25,{}},
  {"Display segment current (mA)",5,15,5,15,{}},
  {"Display seconds per reading (s)",1,8,1,3,{}},
  {"Status LED brightness (%)",0,100,1,100,{}},
  {"Status LED mode",0,2,1,1,{"Off", "Online", "Connection status"}},
  {"Buzzer frequency (Hz)",1000,5000,100,4000,{}},
  {"Buzzer pattern",0,2,1,0,{"Standard", "Short", "Triple critical"}},
  {"Wi-Fi TX limit (dBm)",2,20,1,20,{}},
  {"Wi-Fi power save",0,2,1,1,{"NONE", "LIGHT", "HIGH"}},
  {"CPU power management",0,2,1,0,{"Fixed 80 MHz", "DFS 40-80 MHz", "DFS + automatic light sleep"}},
  {"BLE TX power (dBm)",-12,9,3,3,{}},
  {"BLE advertising interval (ms)",100,500,10,100,{}},
  {"BLE advertising window (ms)",1000,5000,100,2000,{}},
  {"TMP112 sleep monitoring",0,1,1,0,{"Off", "Enabled"}},
  {"TMP112 sleep high threshold (°C)",0,80,1,45,{}},
  {"Model sleep current (µA)",0,100000,1,0,{}},
  {"Model awake baseline (µA)",0,500000,1,0,{}},
  {"Model Wi-Fi increment (µA)",0,500000,1,0,{}},
  {"Model BLE increment (µA)",0,500000,1,0,{}},
  {"Model display increment (µA)",0,500000,1,0,{}},
  {"Model buzzer increment (µA)",0,500000,1,0,{}},

};
static_assert(sizeof(controls)/sizeof(controls[0])==CONTROL_COUNT);
struct HardwareSettings {
  int32_t values[CONTROL_COUNT]{};
  HardwareSettings() { for(unsigned i=0;i<CONTROL_COUNT;++i) values[i]=controls[i].initial; }
  int operator[](Control key) const {return values[key];}
  const char *choice(Control key) const {return controls[key].choices[values[key]];}
  bool valid() const {
    for(unsigned i=0;i<CONTROL_COUNT;++i) {
      auto &c=controls[i]; auto v=values[i];
      if(v<c.min || v>c.max || (v-c.min)%c.step)return false;
    }
    return true;
  }
};
inline HardwareSettings hw;
inline auto hardware_preference() {
  return esphome::global_preferences->make_preference<HardwareSettings>(0x564d4857UL,true);
}
inline void load_hardware() {
  HardwareSettings s;
  hw=hardware_preference().load(&s)&&s.valid()?s:HardwareSettings{};
}
inline bool save_hardware(const HardwareSettings &s) {
  if(!s.valid())return false;
  bool changed=false;
  for(unsigned i=0;i<CONTROL_COUNT;++i)changed|=s.values[i]!=hw.values[i];
  if(!changed)return true;
  if(!hardware_preference().save(&s)||!esphome::global_preferences->sync())return false;
  hw=s;
  return true;
}
inline bool change_hardware(unsigned key,float value) {
  if(key>=CONTROL_COUNT || !std::isfinite(value) || value<controls[key].min ||
     value>controls[key].max || std::trunc(value)!=value)return false;
  auto next=hw;
  next.values[key]=static_cast<int>(value);
  return save_hardware(next);
}
// No user-supplied strings. Labels and choices are compile-time literals.
inline std::string hardware_json() {
  std::string out="[";
  for(unsigned i=0;i<CONTROL_COUNT;++i){
    const auto &c=controls[i];
    if(i)out+=",";
    out+="[\"";out+=c.label;out+="\",";
    out+=std::to_string(hw.values[i])+","+std::to_string(c.min)+","+std::to_string(c.max)+","+std::to_string(c.step)+",[";
    for(unsigned n=0;n<3 && c.choices[n];++n){
      if(n)out+=",";
      out+="\"";out+=c.choices[n];out+="\"";
    }
    out+="]]";
  }
  return out+"]";
}
}
