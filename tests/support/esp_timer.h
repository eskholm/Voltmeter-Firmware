#pragma once
#include <cstdint>
constexpr int ESP_OK=0,ESP_TIMER_TASK=0;
using esp_timer_handle_t=void*;
struct esp_timer_create_args_t {void(*callback)(void*);void* arg;int dispatch_method;const char* name;bool skip_unhandled_events;};
inline bool create_fail=false,start_fail=false;
inline int create_calls=0;
inline uint64_t guard_us=0;
inline void(*timer_callback)(void*)=nullptr;
inline int esp_timer_create(const esp_timer_create_args_t* a,void** h){++create_calls;*h=(void*)1;timer_callback=a->callback;return create_fail?-1:0;}
inline int esp_timer_start_once(void*,uint64_t t){guard_us=t;return start_fail?-1:0;}

inline bool stop_fail=false;
inline int esp_timer_stop(void*) {return stop_fail?-1:0;}
