#include "activity.h"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace voltmeter;
static bool near(float a, float b) { return std::abs(a-b) < 0.0001f; }
int main() {
  Activity a{};
  assert(a.history_json(0) == "[]");
  a.begin(100, false, 100);
  auto initial = a.snapshot(100);
  assert(initial.wakes == 0 && std::isnan(initial.previous_sleep_s) && std::isnan(initial.previous_awake_s));
  assert(near(initial.awake_s, .1f) && std::isnan(initial.min_v));
  a.wifi(100,true); a.wifi(200,true); a.ble(100,true);
  a.display(200,true); a.buzzer(300,true); a.buzzer(450,false);
  a.display(500,false); a.display(600,true); a.ble(600,false);
  a.wifi_failure(); a.ha_failure(); a.ha_failure();
  a.sample(500,12.25f,22.75f); a.sample(550, NAN, -1.375f);
  a.sample(850,13.50f,INFINITY); a.sample(950,99.f,NAN);
  assert(a.history_json(1500) == "[[1,12.250,22.750],[0,null,-1.375],[0,13.500,null],[0,null,null]]");
  auto s = a.snapshot(1000);
  assert(near(s.awake_s,1) && near(s.duty_percent,100));
  assert(near(s.wifi_s,.9f) && near(s.ble_s,.5f) && near(s.display_s,.7f) && near(s.buzzer_s,.15f));
  assert(s.wifi_failures==1 && s.ha_failures==2);
  assert(near(s.min_v,12.25f) && near(s.max_v,13.5f) && near(s.min_c,-1.375f) && near(s.max_c,22.75f));
  assert(std::isnan(s.estimated_ma({})));
  assert(std::isnan(s.estimated_ma({.1f, 10, 5, 1, 2, NAN})));
  assert(std::isnan(s.estimated_ma({.1f, 10, 5, 1, 2, -1})));
  assert(near(s.estimated_ma({.1f, 10, 5, 1, 2, 1}), 16.55f));
  a.sleep(1000); a.sleep(2000); // teardown is idempotent
  a.begin(10200,true,200); // wake early, no configured timer used
  s = a.snapshot(11000);
  assert(s.wakes==1 && near(s.previous_sleep_s,9) && near(s.previous_awake_s,1));
  assert(near(s.awake_s,2) && near(s.sleep_s,9) && near(s.duty_percent,200.f/11));
  assert(near(s.wifi_s,.9f) && near(s.ble_s,.5f) && near(s.display_s,.7f) && near(s.buzzer_s,.15f));
  assert(near(s.estimated_ma({.1f, 10, 5, 1, 2, 1}), (16.55f + 10 + .9f)/11));
  assert(a.history_json(11000).find("[[10,12.250,22.750]") == 0);
  a.sleep(12000);
  a.begin(22000,true);
  s = a.snapshot(22000);
  assert(s.wakes==2 && near(s.previous_awake_s,2) && near(s.previous_sleep_s,10));
  assert(near(s.sleep_s,19) && near(s.awake_s,3));
  assert(s.wifi_failures==1 && s.ha_failures==2);
  for(unsigned i=0;i<35;++i)a.sample(22000+1000*i,12,static_cast<float>(i));
  auto history=a.history_json(57000);
  assert(history.find("[[32,12.000,3.000]")==0);
  assert(history.find("[1,12.000,34.000]]")!=std::string::npos);
  assert(near(a.snapshot(57000).max_v,13.5f)); // lifetime extrema survive ring wrap
  a.sleep(58000); a.begin(1000,true);
  assert(a.history_json(1000)=="[]" && a.snapshot(1000).wakes==0); // reversed clock
  a.sample(1000,12,22); a.sleep(2000); a.begin(999999,false);
  assert(a.history_json(999999)=="[]" && std::isnan(a.snapshot(999999).min_c));
  a.sleep(1000000); a.begin(9000000000ULL,true);
  s=a.snapshot(9000000100ULL);
  assert(s.sleep_s==8999000.f && near(s.awake_s,.101f));
  assert(s.wifi_failures==0 && s.ha_failures==0);
  std::cout << "PASS RTC activity, overlapping hardware time, calibrated current estimate, 32-reading ring, reset and >32-bit elapsed times. RTC bytes " << sizeof(Activity) << "\n";
}
