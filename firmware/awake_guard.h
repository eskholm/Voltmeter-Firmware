#pragma once
#include "sleep_pins.h"
#include "battery_policy.h"
#include "rtc_schedule.h"
RTC_DATA_ATTR static voltmeter::PolicyState voltmeter_battery_state;
RTC_DATA_ATTR static uint32_t voltmeter_report_sequence = 0;
#include "esp_timer.h"
#include "esp_wifi.h"
#include "driver/ledc.h"
// Separate from the ESPHome main-loop scheduler; still not a hardware watchdog.
[[noreturn]] static inline void voltmeter_emergency_sleep() {
  esp_wifi_stop();  // ESP_ERR_WIFI_NOT_INIT on early recovery is harmless.
  ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
#ifdef ESP_PLATFORM
  ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_2, 0);
#endif
  voltmeter_release_holds();
  voltmeter_hold_sleep_pins();
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  const auto now = voltmeter_now_ms();
  // Fault recovery must not re-enter a3-second alarm/reset storm.
  voltmeter_schedule.fault_backoff_ms=now+3600000ULL;
  if (voltmeter::due(voltmeter_schedule, now)) voltmeter::consume_report(voltmeter_schedule, now);
  esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(voltmeter::remaining_ms(voltmeter_schedule, now)) * 1000ULL);
  // Normal chip-temperature sampling releases its driver before ADC/radio work.
  // This emergency path must not race the main task with peripheral-driver calls.
  esp_deep_sleep_start();
  __builtin_unreachable();
}
static esp_timer_handle_t voltmeter_guard_timer;
static inline void voltmeter_extend_guard(uint64_t microseconds) {
  if (voltmeter_guard_timer == nullptr || esp_timer_stop(voltmeter_guard_timer) != ESP_OK ||
      esp_timer_start_once(voltmeter_guard_timer, microseconds) != ESP_OK)
    voltmeter_emergency_sleep();
}
static inline void voltmeter_configuration_guard() { voltmeter_extend_guard(310000000ULL); }
static inline void voltmeter_manual_guard() { voltmeter_extend_guard(40000000ULL); }
static inline void voltmeter_start_guard() {
  // Reset storms that reach this hook get one full hour without radio/measurement.
  const auto reason = esp_reset_reason();
  if (reason == ESP_RST_BROWNOUT || reason == ESP_RST_TASK_WDT ||
      reason == ESP_RST_INT_WDT || reason == ESP_RST_WDT || reason == ESP_RST_PANIC)
    voltmeter_emergency_sleep();
  const esp_timer_create_args_t config = {
      .callback = [](void *) { voltmeter_emergency_sleep(); },
      .arg = nullptr, .dispatch_method = ESP_TIMER_TASK,
      .name = "awake_limit", .skip_unhandled_events = true};
  if (esp_timer_create(&config, &voltmeter_guard_timer) != ESP_OK ||
      esp_timer_start_once(voltmeter_guard_timer, 40000000ULL) != ESP_OK)
    voltmeter_emergency_sleep();
}
