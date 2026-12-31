#pragma once
#include_next "esp_sleep.h"
constexpr int ESP_SLEEP_WAKEUP_GPIO=1,ESP_SLEEP_WAKEUP_EXT0=2,ESP_SLEEP_WAKEUP_EXT1=3;
inline int wake_cause=0;inline int esp_sleep_get_wakeup_cause(){return wake_cause;}
