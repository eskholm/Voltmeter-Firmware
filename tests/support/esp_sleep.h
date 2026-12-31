#pragma once
#include <cstdint>
constexpr int ESP_SLEEP_WAKEUP_ALL=0;
inline uint64_t sleep_us=0;
struct SleepEntered {};
inline void esp_sleep_disable_wakeup_source(int){}
inline void esp_sleep_enable_timer_wakeup(uint64_t t){sleep_us=t;}
[[noreturn]] inline void esp_deep_sleep_start(){throw SleepEntered{};}

constexpr int ESP_GPIO_WAKEUP_GPIO_HIGH=1,ESP_GPIO_WAKEUP_GPIO_LOW=0;
inline unsigned long long wake_mask{};inline int wake_polarity{};
inline void esp_deep_sleep_enable_gpio_wakeup(unsigned long long mask,int mode){wake_mask=mask;wake_polarity=mode;}
