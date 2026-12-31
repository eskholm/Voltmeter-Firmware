#pragma once
#include <string>
namespace esphome {inline std::string get_mac_address(){return "AABBCCDDEEFF";}}
extern unsigned long long fake_ms;
inline unsigned millis(){return static_cast<unsigned>(fake_ms);}
#define ESP_LOGW(...) ((void)0)
