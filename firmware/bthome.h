#pragma once
#include <cmath>
#include <cstdint>
#include <vector>

namespace voltmeter {
inline uint64_t beacon_until{};
// ESPHome adds flags and the service-data AD header. Up to 25 payload bytes.
// Trigger-based BTHome v2. Keep object IDs in ascending order.
inline std::vector<uint8_t> bthome_packet(uint32_t sequence,float voltage,float ambient,float chip,
                                          bool low,bool charging,bool critical) {
  std::vector<uint8_t> data;
  data.reserve(25);
  data.insert(data.end(),{0xd2,0xfc,0x44,0x00,static_cast<uint8_t>(sequence)});
  auto word=[&](uint8_t id,int value){
    const auto bits=static_cast<uint16_t>(value);
    data.insert(data.end(),{id,static_cast<uint8_t>(bits),static_cast<uint8_t>(bits>>8)});
  };
  if(std::isfinite(ambient)&&std::abs(ambient)<200){
    word(0x02,std::lround(ambient*100.f));
    // Never let chip temperature take the first (ambient) slot.
    if(std::isfinite(chip)&&std::abs(chip)<200)word(0x02,std::lround(chip*100.f));
  }
  if(std::isfinite(voltage)&&voltage>=5&&voltage<=40)word(0x0c,std::lround(voltage*1000.f));
  data.insert(data.end(),{0x15,uint8_t(low),0x16,uint8_t(charging),0x26,uint8_t(critical),0x3e});
  for(unsigned shift=0;shift<32;shift+=8)data.push_back(uint8_t(sequence>>shift));
  return data;
}
}
