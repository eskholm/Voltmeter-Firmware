#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <cstdlib>
#include <cmath>
namespace voltmeter {
struct LegacyUserSettings {
  uint16_t warning12{12000}, critical12{10500}, warning24{24000}, critical24{21000};
  uint16_t report_minutes{60};
  uint8_t audible{1};
  char name[33]{"Voltmeter"};
};
struct UserSettings : LegacyUserSettings { uint8_t mode{0}; };
inline bool operational_mode(uint8_t mode) { return mode==12||mode==24; }
inline const char *mode_name(uint8_t mode) { return mode==12?"12V":mode==24?"24V":"Unconfigured"; }
inline UserSettings settings;
inline bool supported_interval(unsigned n) { return n==1||n==15||n==30||n==60||n==120||n==240||n==720||n==1440; }
inline bool valid_legacy_fields(const LegacyUserSettings &s) {
  if(!supported_interval(s.report_minutes)||s.audible>1||!s.name[0]||!std::memchr(s.name,0,sizeof(s.name)))return false;
  for(const char *p=s.name;*p;++p)if(static_cast<unsigned char>(*p)<32||*p==127)return false;
  // Fixed hysteresis: warning +0.4/+0.8V, critical +0.7/+1.4V.
  return s.critical12>=8000 && s.warning12<=18000 && s.critical12+700<s.warning12 &&
         s.warning12+400<=20000 && s.critical24>=16000 && s.warning24<=36000 &&
         s.critical24+1400<s.warning24 && s.warning24+800<=40000;
}
inline bool valid_settings(const UserSettings &s) { return (s.mode==0||operational_mode(s.mode))&&valid_legacy_fields(s); }
inline bool equal_settings(const UserSettings &a,const UserSettings &b) {
 return a.mode==b.mode&&a.warning12==b.warning12&&a.critical12==b.critical12&&a.warning24==b.warning24&&a.critical24==b.critical24&&a.report_minutes==b.report_minutes&&a.audible==b.audible&&std::strcmp(a.name,b.name)==0;
}
inline bool parse_voltage(const std::string &text,uint16_t &out) {
 if(text.empty()||text.size()>6)return false;
 unsigned v=0,decimals=0;bool dot=false, digit=false;
 for(char c:text){if(c=='.'&&!dot){dot=true;continue;}if(c<'0'||c>'9')return false;digit=true;v=v*10+c-'0';if(dot&&++decimals>2)return false;}
 if(!digit||text.back()=='.')return false;
 if(!dot)v*=100;else if(decimals==1)v*=10;
 if(v>4000)return false;
 out=static_cast<uint16_t>(v*10);return true;
}
// Persisted schema1 is retained only as a binary migration decoder. It has no
// software mode: migration must require explicit selection, never infer12V.
struct LegacySettingsRecord {uint32_t magic{0x564d5354};uint16_t version{1},size{sizeof(LegacyUserSettings)};LegacyUserSettings data{};uint32_t crc{};};
struct SettingsRecord {uint32_t magic{0x564d5354};uint16_t version{2},size{sizeof(UserSettings)};UserSettings data{};uint32_t crc{};};
static_assert(sizeof(LegacyUserSettings)==44&&sizeof(LegacySettingsRecord)==56,"Review schema1 ABI before migration");
template<class Record> inline uint32_t settings_crc_fields(const Record &r,bool has_mode) {
 uint32_t c=0xffffffff;
 auto byte=[&](uint8_t v){c^=v;for(int i=0;i<8;++i)c=(c>>1)^((c&1)?0xedb88320UL:0);};
 auto word=[&](uint32_t v,int n){for(int i=0;i<n;++i)byte((v>>(i*8))&255);};
 word(r.magic,4);word(r.version,2);word(r.size,2);
 for(auto v:{r.data.warning12,r.data.critical12,r.data.warning24,r.data.critical24,r.data.report_minutes})word(v,2);
 byte(r.data.audible);for(char v:r.data.name)byte(static_cast<uint8_t>(v));
 (void)has_mode;return ~c;
}
inline uint32_t settings_crc(const LegacySettingsRecord &r) { return settings_crc_fields(r,false); }
inline uint32_t settings_crc(const SettingsRecord &r) {
 // Continue the exact schema1 field CRC with the appended mode byte.
 uint32_t c=~settings_crc_fields(r,true);c^=r.data.mode;
 for(int i=0;i<8;++i)c=(c>>1)^((c&1)?0xedb88320UL:0);
 return ~c;
}
inline bool valid_record(const SettingsRecord &r) {return r.magic==0x564d5354&&r.version==2&&r.size==sizeof(UserSettings)&&valid_settings(r.data)&&r.crc==settings_crc(r);}
inline bool valid_record(const LegacySettingsRecord &r) {return r.magic==0x564d5354&&r.version==1&&r.size==sizeof(LegacyUserSettings)&&valid_legacy_fields(r.data)&&r.crc==settings_crc(r);}
inline std::string json_string(const std::string &s) {
 std::string out="\"";for(unsigned char c:s){if(c=='"'||c=='\\'){out+='\\';out+=c;}else if(c>=32)out+=c;}return out+'"';
}
}
