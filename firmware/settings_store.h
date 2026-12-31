#pragma once
#include "consumer_settings.h"
#include "esphome/core/preferences.h"
namespace voltmeter {
// New independent namespace/key. Existing Wi-Fi, API and factory calibration IDs stay unchanged.
static constexpr uint32_t SETTINGS_KEY=0x564d5354UL;
// This record is independent of Wi-Fi, thresholds, calibration and API identity.
// Only a native API state subscription completes onboarding.
static constexpr uint32_t HA_PAIR_KEY=0x564d4841UL, HA_PAIR_MAGIC=0x48410101UL;
// Keep temperature trim independent of the existing settings record and ADC calibration.
static constexpr uint32_t TMP112_TRIM_KEY=0x564d5443UL;
// Store both hysteresis pairs in one NVS blob, independent of SettingsRecord v2.
static constexpr uint32_t CHARGE_LIMITS_KEY=0x564d434cUL;
// Independent radio preference: old installations retain both transports.
enum class RadioMode : uint8_t { WIFI=1, BLE=2, BOTH=3 };
inline RadioMode radio_mode=RadioMode::BOTH;
inline bool wifi_enabled(){return radio_mode!=RadioMode::BLE;}
inline bool ble_enabled(){return radio_mode!=RadioMode::WIFI;}
inline const char *radio_mode_name(){return radio_mode==RadioMode::WIFI?"Wi-Fi":radio_mode==RadioMode::BLE?"Bluetooth":"Both";}
inline bool parse_radio_mode(const std::string &name,RadioMode &mode){
 if(name=="Wi-Fi")mode=RadioMode::WIFI;
 else if(name=="Bluetooth")mode=RadioMode::BLE;
 else if(name=="Both")mode=RadioMode::BOTH;
 else return false;
 return true;
}
inline void load_radio_mode(){
 uint32_t v{};
 auto p=esphome::global_preferences->make_preference<uint32_t>(0x564d5244UL,true);
 radio_mode=p.load(&v)&&v>=1&&v<=3?static_cast<RadioMode>(v):RadioMode::BOTH;
}
inline bool save_radio_mode(RadioMode mode){
 uint32_t v=static_cast<uint32_t>(mode);
 if(v<1||v>3)return false;
 if(mode==radio_mode)return true;
 auto p=esphome::global_preferences->make_preference<uint32_t>(0x564d5244UL,true);
 if(!p.save(&v)||!esphome::global_preferences->sync())return false;
 radio_mode=mode;return true;
}
struct ChargeLimits {
 uint16_t start12{13500}, stop12{13200}, start24{27000}, stop24{26400};  // mV
};
inline ChargeLimits charge_limits;
inline bool valid_charge_limits(const ChargeLimits &v) {
 return v.stop12>=10400 && v.stop12<v.start12 && v.start12<=18000 &&
        v.stop24>=20800 && v.stop24<v.start24 && v.start24<=36000 &&
        v.start12%10==0 && v.stop12%10==0 && v.start24%10==0 && v.stop24%10==0;
}
inline auto &charge_preference() {
 static auto pref=esphome::global_preferences->make_preference<ChargeLimits>(CHARGE_LIMITS_KEY,true);
 return pref;
}
inline void load_charge_limits() {
 ChargeLimits stored{};
 charge_limits=charge_preference().load(&stored)&&valid_charge_limits(stored)?stored:ChargeLimits{};
}
inline bool save_charge_limits(const ChargeLimits &v) {
 if(!valid_charge_limits(v))return false;
 if(v.start12==charge_limits.start12 && v.stop12==charge_limits.stop12 &&
    v.start24==charge_limits.start24 && v.stop24==charge_limits.stop24)return true;
 if(!charge_preference().save(&v)||!esphome::global_preferences->sync())return false;
 charge_limits=v;
 return true;
}
inline int32_t temperature_tenths{};
inline void load_temperature_trim() {
 int32_t value{};
 auto pref=esphome::global_preferences->make_preference<int32_t>(TMP112_TRIM_KEY,true);
 temperature_tenths=pref.load(&value)&&value>=-100&&value<=100?value:0;
}
inline bool save_temperature_trim(float offset) {
 if(!std::isfinite(offset)||offset < -10 || offset > 10)return false;
 int32_t value=std::lround(offset*10);
 if(value==temperature_tenths)return true;
 auto pref=esphome::global_preferences->make_preference<int32_t>(TMP112_TRIM_KEY,true);
 if(!pref.save(&value)||!esphome::global_preferences->sync())return false;
 temperature_tenths=value;
 return true;
}
inline bool ha_paired() {
 uint32_t marker{};
 auto pref=esphome::global_preferences->make_preference<uint32_t>(HA_PAIR_KEY,true);
 return pref.load(&marker)&&marker==HA_PAIR_MAGIC;
}
inline bool mark_ha_paired() {
 if(ha_paired())return true;
 auto pref=esphome::global_preferences->make_preference<uint32_t>(HA_PAIR_KEY,true);
 uint32_t marker=HA_PAIR_MAGIC;
 return pref.save(&marker)&&esphome::global_preferences->sync();
}
inline bool load_settings() {
 auto p=esphome::global_preferences->make_preference<SettingsRecord>(SETTINGS_KEY,true);SettingsRecord r{};
 if(p.load(&r)&&valid_record(r)){settings=r.data;return true;}
 // Schema1 used a physical selector, so no confirmed software mode exists.
 auto legacy_pref=esphome::global_preferences->make_preference<LegacySettingsRecord>(SETTINGS_KEY,true);
 LegacySettingsRecord legacy{};
 if(legacy_pref.load(&legacy)&&valid_record(legacy)){
  settings={};static_cast<LegacyUserSettings &>(settings)=legacy.data;settings.mode=0;
  return true; // RAM migration only; first explicit changed save writes schema2.
 }
 // Older firmware had implicit defaults, not a saved consumer record.
 // Missing/corrupt/unknown formats use safe defaults without rewriting any flash.
 settings={};return false;
}
inline bool save_settings(const UserSettings &candidate) {
 if(!valid_settings(candidate))return false;
 if(equal_settings(candidate,settings))return true;
 SettingsRecord r{};r.data=candidate;r.crc=settings_crc(r);
 auto p=esphome::global_preferences->make_preference<SettingsRecord>(SETTINGS_KEY,true);
 if(!p.save(&r)||!esphome::global_preferences->sync())return false;
 settings=candidate;return true;
}
}
