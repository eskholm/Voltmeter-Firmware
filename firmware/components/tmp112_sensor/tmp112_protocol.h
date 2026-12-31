#pragma once
#include <cstdint>
namespace esphome::tmp112_sensor::protocol {
constexpr uint8_t TEMPERATURE=0, CONFIGURATION=1;
constexpr uint16_t SHUTDOWN=0x6100, ONE_SHOT=0xe100;
// TI SBOS473L, sections 7.3.2.5 and 7.5. Interrupt mode, one fault,
// active low, 12-bit, continuous conversion every four seconds.
constexpr uint8_t LOW_LIMIT=2, HIGH_LIMIT=3, ALERT_RESPONSE=0x0c;
constexpr uint16_t MONITOR=0x6200, CONFIG_MASK=0x7fd0, AL=0x0020;
constexpr int HYSTERESIS_STEPS=2*16;
constexpr uint32_t SAMPLE_GUARD_MS=5000;
constexpr uint32_t FIRST_READ_MS=40, DEADLINE_MS=100;
constexpr uint16_t COMPLETE=0x8000;
inline bool shutdown_verified(uint16_t c) { return (c & 0x6110)==0x6100; }
inline constexpr float temperature_c(uint16_t r) { return static_cast<int16_t>(r)/256.0f; }
inline constexpr bool valid_temperature(uint16_t r) { const float t=temperature_c(r);return t>=-40 && t<=125 && (r&15)==0; }
}
