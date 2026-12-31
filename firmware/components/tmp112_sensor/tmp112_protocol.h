#pragma once
#include <cstdint>
namespace esphome::tmp112_sensor::protocol {
constexpr uint8_t TEMPERATURE=0, CONFIGURATION=1;
constexpr uint16_t SHUTDOWN=0x6100, ONE_SHOT=0xe100;
constexpr uint32_t FIRST_READ_MS=40, DEADLINE_MS=100;
constexpr uint16_t COMPLETE=0x8000;
inline bool shutdown_verified(uint16_t c) { return (c & 0x6110)==0x6100; }
inline constexpr float temperature_c(uint16_t r) { return static_cast<int16_t>(r)/256.0f; }
inline constexpr bool valid_temperature(uint16_t r) { const float t=temperature_c(r);return t>=-40 && t<=125 && (r&15)==0; }
}
