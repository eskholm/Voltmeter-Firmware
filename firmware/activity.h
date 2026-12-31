#pragma once
#include "esp_attr.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <type_traits>

namespace voltmeter {
// All six entries refer to the same supply and voltage. Awake is the no-radio,
// blank-display baseline. Each accessory is a measured *increment* above it,
// so concurrent activities do not charge the awake baseline twice.
struct ActivityCurrents {
  float sleep_ma{}, awake_ma{}, wifi_extra_ma{}, ble_extra_ma{}, display_extra_ma{}, buzzer_extra_ma{};
};

struct ActivitySnapshot {
  float awake_s{}, sleep_s{}, previous_awake_s{NAN}, previous_sleep_s{NAN};
  float wifi_s{}, ble_s{}, display_s{}, buzzer_s{}, duty_percent{NAN};
  float min_v{NAN}, max_v{NAN}, min_c{NAN}, max_c{NAN};
  uint32_t wakes{}, wifi_failures{}, ha_failures{};

  float estimated_ma(const ActivityCurrents &m) const {
    const double total = double(awake_s) + sleep_s;
    if (total <= 0) return NAN;
    for (float value : {m.sleep_ma, m.awake_ma, m.wifi_extra_ma, m.ble_extra_ma,
                        m.display_extra_ma, m.buzzer_extra_ma}) {
      if (!std::isfinite(value) || value <= 0) return NAN;
    }
    const double weighted = double(sleep_s) * m.sleep_ma + double(awake_s) * m.awake_ma +
        double(wifi_s) * m.wifi_extra_ma + double(ble_s) * m.ble_extra_ma +
        double(display_s) * m.display_extra_ma + double(buzzer_s) * m.buzzer_extra_ma;
    const float result = static_cast<float>(weighted / total);
    return std::isfinite(result) ? result : NAN;
  }
};

// RTC-backed elapsed time, not UTC. Never arm a wake, write NVS or poll a sensor.
// Active time starts at the ESP timer epoch. ROM time before that epoch and the
// gap from the final shutdown hook to real sleep are part of the sleep estimate.
class Activity {
 public:
  static constexpr unsigned CAPACITY = 32;
  void begin(uint64_t now_ms, bool deep_sleep_wake, uint64_t boot_elapsed_ms = 0) {
    const uint64_t start = now_ms >= boot_elapsed_ms ? now_ms - boot_elapsed_ms : 0;
    if (deep_sleep_wake && magic_ == MAGIC && sleeping_ && now_ms >= sleep_at_ &&
        used_ <= CAPACITY && head_ < CAPACITY) {
      // Millisecond rounding can place the timer epoch just before sleep_at_.
      awake_at_ = start < sleep_at_ ? sleep_at_ : start;
      previous_sleep_ = awake_at_ - sleep_at_;
      slept_ += previous_sleep_;
      increment_(wakes_);
    } else {
      *this = Activity{};
      magic_ = MAGIC;
      awake_at_ = start;
    }
    sleeping_ = false;
  }
  void sleep(uint64_t now_ms) {
    if (!active_() || now_ms < awake_at_) return;
    wifi(now_ms, false);
    ble(now_ms, false);
    display(now_ms, false);
    buzzer(now_ms, false);
    previous_awake_ = now_ms - awake_at_;
    awake_ += previous_awake_;
    sleep_at_ = now_ms;
    sleeping_ = true;
  }
  void wifi(uint64_t now_ms, bool on) { if (active_()) wifi_.set(now_ms, on); }
  void ble(uint64_t now_ms, bool on) { if (active_()) ble_.set(now_ms, on); }
  void display(uint64_t now_ms, bool on) { if (active_()) display_.set(now_ms, on); }
  void buzzer(uint64_t now_ms, bool on) { if (active_()) buzzer_.set(now_ms, on); }
  void wifi_failure() { if (active_()) increment_(wifi_failures_); }
  void ha_failure() { if (active_()) increment_(ha_failures_); }

  // The caller supplies the same accepted readings as the primary HA sensors.
  void sample(uint64_t now_ms, float volts, float temperature) {
    if (!active_()) return;
    if (!std::isfinite(volts) || volts < 5 || volts > 40) volts = NAN;
    if (!std::isfinite(temperature) || temperature < -65 || temperature > 160) temperature = NAN;
    extrema_(volts, min_v_, max_v_);
    extrema_(temperature, min_c_, max_c_);
    history_[head_] = {now_ms, volts, temperature};
    head_ = (head_ + 1) % CAPACITY;
    if (used_ < CAPACITY) ++used_;
  }

  ActivitySnapshot snapshot(uint64_t now_ms) const {
    ActivitySnapshot s;
    if (magic_ != MAGIC) return s;
    const uint64_t awake = awake_ + (active_() && now_ms > awake_at_ ? now_ms - awake_at_ : 0);
    s.awake_s = seconds_(awake);
    s.sleep_s = seconds_(slept_);
    if (wakes_) {
      s.previous_awake_s = seconds_(previous_awake_);
      s.previous_sleep_s = seconds_(previous_sleep_);
    }
    if (awake || slept_) s.duty_percent = static_cast<float>(100.0 * awake / (double(awake) + slept_));
    s.wifi_s = seconds_(wifi_.elapsed(now_ms));
    s.ble_s = seconds_(ble_.elapsed(now_ms));
    s.display_s = seconds_(display_.elapsed(now_ms));
    s.buzzer_s = seconds_(buzzer_.elapsed(now_ms));
    s.wakes = wakes_;
    s.wifi_failures = wifi_failures_;
    s.ha_failures = ha_failures_;
    s.min_v = min_v_; s.max_v = max_v_; s.min_c = min_c_; s.max_c = max_c_;
    return s;
  }

  // Allocate only when the history is requested. Oldest first, [age_s, V, C].
  std::string history_json(uint64_t now_ms) const {
    if (magic_ != MAGIC || used_ > CAPACITY || head_ >= CAPACITY) return "[]";
    std::string json;
    json.reserve(2 + 32 * used_);
    json += '[';
    for (unsigned i = 0; i < used_; ++i) {
      const auto &h = history_[(head_ + CAPACITY - used_ + i) % CAPACITY];
      if (i) json += ',';
      json += '[';
      if (now_ms < h.at) json += "null";
      else json += std::to_string((now_ms - h.at) / 1000);
      json += ','; append_number_(json, h.volts);
      json += ','; append_number_(json, h.temp);
      json += ']';
    }
    json += ']';
    return json;
  }

 private:
  static constexpr uint32_t MAGIC = 0x564d4101;
  struct Duration {
    uint64_t total{}, since{};
    bool on{};
    uint64_t elapsed(uint64_t now_ms) const {
      return total + (on && now_ms > since ? now_ms - since : 0);
    }
    void set(uint64_t now_ms, bool requested) {
      if (on == requested) return;
      if (requested) since = now_ms;
      else total = elapsed(now_ms);
      on = requested;
    }
  };
  struct Reading { uint64_t at; float volts, temp; };
  static void increment_(uint32_t &v) { if (v != UINT32_MAX) ++v; }
  static float seconds_(uint64_t ms) { return static_cast<float>(ms / 1000.0); }
  static void extrema_(float value, float &lo, float &hi) {
    if (!std::isfinite(value)) return;
    if (!std::isfinite(lo) || value < lo) lo = value;
    if (!std::isfinite(hi) || value > hi) hi = value;
  }
  static void append_number_(std::string &out, float value) {
    if (!std::isfinite(value)) { out += "null"; return; }
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%.3f", value);
    out += buf;
  }
  bool active_() const { return magic_ == MAGIC && !sleeping_; }
  uint32_t magic_{}, wakes_{}, wifi_failures_{}, ha_failures_{};
  uint64_t awake_at_{}, awake_{}, sleep_at_{}, slept_{}, previous_awake_{}, previous_sleep_{};
  bool sleeping_{};
  Duration wifi_{}, ble_{}, display_{}, buzzer_{};
  float min_v_{NAN}, max_v_{NAN}, min_c_{NAN}, max_c_{NAN};
  uint8_t head_{}, used_{};
  Reading history_[CAPACITY]{};
};
static_assert(std::is_trivially_copyable<Activity>::value && sizeof(Activity) <= 768,
              "Keep volatile history bounded in RTC memory");
RTC_DATA_ATTR inline Activity activity{};
}  // namespace voltmeter
