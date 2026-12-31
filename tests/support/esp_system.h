#pragma once
constexpr int ESP_RST_POWERON=1,ESP_RST_BROWNOUT=2,ESP_RST_TASK_WDT=3,ESP_RST_INT_WDT=4,ESP_RST_WDT=5,ESP_RST_PANIC=6,ESP_RST_DEEPSLEEP=7;
inline int reset_reason=ESP_RST_POWERON;
inline int esp_reset_reason(){return reset_reason;}
