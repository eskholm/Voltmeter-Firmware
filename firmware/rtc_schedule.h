#pragma once
#include "hourly_schedule.h"
#include "esp_attr.h"
#include <sys/time.h>
RTC_DATA_ATTR static voltmeter::Schedule voltmeter_schedule;
static inline uint64_t voltmeter_now_ms() {
  timeval tv{}; gettimeofday(&tv, nullptr);
  return static_cast<uint64_t>(tv.tv_sec) * 1000 + tv.tv_usec / 1000;
}
