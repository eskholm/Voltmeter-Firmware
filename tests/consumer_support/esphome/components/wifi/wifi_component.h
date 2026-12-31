#pragma once
#include <string>
namespace esphome::wifi {
struct SavedWifiSettings {char ssid[33];char password[65];};
struct WiFiAP {std::string ssid,password;void set_ssid(const std::string&s){ssid=s;}void set_password(const std::string&s){password=s;}};
struct WiFi {bool enabled{},has{true};int enables{},disables{};unsigned timeout{};WiFiAP ap{},sta{};
 void clear_sta(){has=false;sta={};}
 void enable(){enabled=true;++enables;has=true;}void disable(){enabled=false;++disables;}void set_ap_timeout(unsigned t){timeout=t;}bool has_sta(){return has;}
 void set_sta(const WiFiAP &v){sta=v;}void start_connecting(const WiFiAP &v){sta=v;}auto get_ap(){return ap;}void set_ap(const WiFiAP &v){ap=v;}
};
inline WiFi wifi;inline WiFi *global_wifi_component=&wifi;
}
