#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
namespace voltmeter {
// Logical font bits A B C D E F G decimal. Physical R7=DP, R8=G
// after the compact-layout row permutation. C1..C4=left..right.
inline uint8_t driver_segments(uint8_t v) {
  return (v & 0x3f) | ((v & 0x40) << 1) | ((v & 0x80) >> 1);
}
constexpr uint8_t DIGIT_SEGMENTS[] = {0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
inline uint8_t status_glyph(char c) {
  if (c >= '0' && c <= '9') return DIGIT_SEGMENTS[c - '0'];
  switch (c) {
    case 'I': return 0x06;
    case 'n': return 0x54;
    case 't': return 0x78;
    case 'C': return 0x39;
    case 'F': return 0x71;
    case 'G': return 0x3d;
    case 'o': return 0x5c;
    case 'H': return 0x76;
    case 'A': return 0x77;
    case 'd': return 0x5e;
    case 'E': return 0x79;
    case 'r': return 0x50;
    case 'S': return 0x6d;
    case 'V': return 0x3e;  // Seven-segment approximation
    case '-': return 0x40;
    default: return 0;
  }
}
inline std::array<uint8_t, 8> status_segments(const std::string &text) {
  std::array<uint8_t, 8> out{};
  for (size_t i = 0; i < 4 && i < text.size(); ++i) out[i] = status_glyph(text[i]);
  return out;
}
// Four digits including the C. Keep tenths when the sign and value fit.
inline std::array<uint8_t, 8> temperature_segments(float c) {
  if (!std::isfinite(c) || c < -65 || c > 160) return status_segments("---C");
  auto out = status_segments("   C");
  const int tenths = std::lround(c * 10.f);
  const bool decimal = tenths >= -99 && tenths <= 999;
  int n = std::abs(decimal ? tenths : static_cast<int>(std::lround(c)));
  int i = 2;
  do {
    out[i--] = DIGIT_SEGMENTS[n % 10];
    n /= 10;
  } while (n || (decimal && i == 1));
  if (decimal) out[1] |= 0x80;
  if (tenths < 0) out[i] = status_glyph('-');
  return out;
}
inline std::array<uint8_t, 8> voltage_segments(float v) {
  std::array<uint8_t, 8> out{};
  if (!std::isfinite(v) || v < 0 || v > 99.99f) {
    for (int i = 0; i < 4; ++i) out[i] = 0x40;  // ----, never a cached sample
    return out;
  }
  int n = static_cast<int>(std::lround(v * 100.0f));
  if (n > 9999) n = 9999;
  for (int i = 3; i >= 0; --i) { out[i] = DIGIT_SEGMENTS[n % 10]; n /= 10; }
  out[1] |= 0x80;
  return out;
}
}
