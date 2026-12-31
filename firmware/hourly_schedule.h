#pragma once
#include <cstdint>
#include <initializer_list>
namespace voltmeter {
// All times use the ESP-IDF RTC-backed system clock, not millis() which restarts
// at every wake. No SNTP/time adjustment is configured in this firmware.
struct Schedule {
  uint64_t next_ms{};
  uint64_t last_manual_ms{};
  bool initialized{};
  bool manual_seen{};
  uint64_t measurement_ms{}, confirmation_ms{}, monitor_ms{}, beep_ms{}, fault_backoff_ms{};
  uint32_t interval_ms{3600000};
  bool wait_release{};  // polarity actually armed immediately before deep sleep
};
static constexpr uint64_t HOUR_MS = 3600000;
inline bool due(Schedule &s, uint64_t now) {
  if (!s.initialized) { s.initialized = true; s.next_ms = now; }
  // Treat a small early timer/RTC rounding error as due, never reset to now+hour
  // on an ordinary manual wake.
  return now + 100 >= s.next_ms;
}
inline void consume_report(Schedule &s, uint64_t now) {
  due(s, now);
  if (s.next_ms <= now + 100)
    s.next_ms += ((now + 100 - s.next_ms) / s.interval_ms + 1) * s.interval_ms;
}
inline bool accept_manual(Schedule &s, uint64_t now, bool gpio_wake, bool pressed) {
  if (!gpio_wake || !pressed) return false;
  if (s.manual_seen && now >= s.last_manual_ms && now - s.last_manual_ms < 1000) return false;
  s.manual_seen = true; s.last_manual_ms = now;
  return true;
}
inline uint32_t remaining_ms(const Schedule &s, uint64_t now) {
  if(s.fault_backoff_ms>now)return static_cast<uint32_t>(s.fault_backoff_ms-now);
  uint64_t deadline=s.next_ms;
  for(auto t:{s.measurement_ms,s.confirmation_ms,s.monitor_ms,s.beep_ms})if(t && (!deadline||t<deadline))deadline=t;
  if(!s.initialized||deadline<=now+100)return 100;
  return static_cast<uint32_t>(deadline-now>86400000?86400000:deadline-now);
}
}
