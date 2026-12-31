#pragma once
#include <initializer_list>
#include <map>
#define RTC_DATA_ATTR
using gpio_num_t=int;
constexpr int GPIO_NUM_1=1,GPIO_NUM_3=3,GPIO_NUM_4=4,GPIO_NUM_5=5,GPIO_NUM_6=6,GPIO_NUM_7=7,GPIO_NUM_10=10,GPIO_NUM_18=18,GPIO_NUM_19=19,GPIO_NUM_20=20,GPIO_NUM_21=21,GPIO_MODE_DISABLE=2,GPIO_MODE_OUTPUT=1,GPIO_MODE_INPUT=0;
inline std::map<int,int> levels,directions,holds;
#include <vector>
#include <utility>
inline std::vector<std::pair<int,int>> pin_writes;
inline bool deep_hold=false;
inline void gpio_deep_sleep_hold_dis(){deep_hold=false;}
inline void gpio_deep_sleep_hold_en(){deep_hold=true;}
inline void gpio_hold_dis(int p){holds[p]=0;}
inline void gpio_hold_en(int p){holds[p]=1;}
inline void gpio_set_direction(int p,int d){directions[p]=d;}
inline void gpio_set_level(int p,int v){levels[p]=v;pin_writes.emplace_back(p,v);}
inline void gpio_pullup_dis(int){}
inline void gpio_pulldown_dis(int){}

struct gpio_config_t { unsigned long long pin_bit_mask{}; int mode{},pull_up_en{},pull_down_en{},intr_type{}; };
constexpr int GPIO_PULLUP_DISABLE=0,GPIO_PULLDOWN_DISABLE=0,GPIO_INTR_DISABLE=0;
inline unsigned gpio_config_calls{};
inline void gpio_config(const gpio_config_t* c){++gpio_config_calls;for(int n=0;n<32;++n)if(c->pin_bit_mask&(1ULL<<n))directions[n]=c->mode;}

inline int gpio_get_level(int p){return levels[p];}

inline int gpio_pulldown_en(gpio_num_t){return 0;}
