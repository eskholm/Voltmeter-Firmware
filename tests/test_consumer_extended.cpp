#include <sys/time.h>
unsigned long long fake_ms=100000;
extern "C" int gettimeofday(timeval *tv,void *) noexcept {
  tv->tv_sec=fake_ms/1000;tv->tv_usec=(fake_ms%1000)*1000;return 0;
}
#include "consumer_runtime.h"
#include <cassert>
#include <iostream>
#include <memory>
#include <vector>
#include <utility>
using namespace voltmeter;
struct EndWake {};
struct RuntimeFixture {
 ConsumerRuntime runtime;
 float supply=12.8f,published=NAN,temp=NAN;
 bool sound{},usb{},station{},ha{},radio_display_overlap{},radio_before_temperature{};
 uint64_t display_until{};
 unsigned adc_reads{},measurements{},reports{},samples_before_radio{};
 std::vector<uint64_t> measured_at,beep_on,beep_off;
 bool previous_sound{};
 RuntimeFixture(bool cold=false,bool mode24=false,bool manual=false) {
  reset_reason=cold?ESP_RST_POWERON:ESP_RST_DEEPSLEEP;
  wake_cause=manual?ESP_SLEEP_WAKEUP_GPIO:0;
  if(mode24&&settings.mode!=24){auto c=settings;c.mode=24;assert(save_settings(c));}
  levels[5]=1;
  auto &io=runtime.io;
  io.adc=[this](){++adc_reads;return supply;};
  io.voltage=[this](){return published;};io.temperature=[this](){return temp;};
  io.isolate=[](bool){};
  io.beep=[this](bool on){
   sound=on;
   if(on!=previous_sound)(on?beep_on:beep_off).push_back(fake_ms);
   previous_sound=on;
  };
  io.led=[](bool){};
  io.temperature_start=[this](){temp=3.25f;};io.temperature_stop=[](){};
  io.temperature_pending=[](){return false;};
  io.display=[this](float){display_until=fake_ms+6000;};
  io.display_off=[this](){display_until=0;};
  io.display_pending=[this](){return fake_ms<display_until;};
  io.show_configuration=[this](){display_until=0;};
  io.show_status=[](const std::string&){};
  io.station=[this](){return station;};io.subscribed=[this](){return ha;};
  io.usb_connected=[this](){return usb;};
  io.publish=[this](float v,bool,bool,bool,uint32_t){published=v;++measurements;measured_at.push_back(fake_ms);};
  io.publish_report=[this](uint32_t){++reports;samples_before_radio=measurements;radio_display_overlap=fake_ms<display_until;radio_before_temperature=!std::isfinite(temp);};
  io.publish_label=[](const std::string&){};
  io.sleep=[](){throw EndWake{};};
  voltmeter_start_guard();runtime.begin();
 }
 void step(){runtime.tick();fake_ms+=10;}
 void awake_for(uint64_t ms) {
  auto end=fake_ms+ms;
  for(;fake_ms<end;)step();
 }
 void until_sleep(uint64_t limit=45000) {
  auto end=fake_ms+limit;
  try{while(fake_ms<end)step();}catch(const EndWake&){return;}
  assert(false&&"runtime failed to enter bounded sleep");
 }
};
void reset_fixture() {
 fake_ms=100000;settings={};esphome::records.clear();esphome::setting_writes=0;
 esphome::save_fail=esphome::sync_fail=false;
 esphome::wifi::wifi={};voltmeter_schedule={};voltmeter_battery_state={};voltmeter_alarm_runtime={};
 voltmeter_initial_portal_attempted=true; // Most cases are normal operation, not first-time setup.
 levels.clear();levels[5]=1;
 auto configured=settings;configured.mode=12;assert(save_settings(configured));
}
void seed_wifi() {
 esphome::wifi::SavedWifiSettings s{};std::strcpy(s.ssid,"test-network");std::strcpy(s.password,"test-password");
 auto p=esphome::global_preferences->make_preference<esphome::wifi::SavedWifiSettings>(88491487UL,true);assert(p.save(&s));
}
void seed_alarm(Alarm state,float voltage,float nominal=12) {
 auto configured=settings;configured.mode=static_cast<uint8_t>(nominal);assert(save_settings(configured));
 initialize_schedule(voltmeter_schedule,voltmeter_battery_state,voltmeter_alarm_runtime,fake_ms,false,settings);
 measured(voltmeter_schedule,voltmeter_battery_state,voltmeter_alarm_runtime,fake_ms,voltage,nominal,settings);
 measured(voltmeter_schedule,voltmeter_battery_state,voltmeter_alarm_runtime,fake_ms+10000,voltage,nominal,settings);
 fake_ms+=10000;
 assert(alarm(voltmeter_battery_state)==state);
 voltmeter_alarm_runtime.exceptional=false;
 voltmeter_schedule.next_ms=fake_ms+3600000;
}
int main() {
 // Each public interval is applied by actual runtime startup from its NVS record;
 // regular measurements retain their independent30-minute phase.
 for(unsigned minutes:{1,15,30,60,120,240,720,1440}) {
  reset_fixture();UserSettings cfg;cfg.mode=12;cfg.report_minutes=minutes;assert(save_settings(cfg));
  const auto writes=esphome::setting_writes;const auto started=fake_ms;
  RuntimeFixture f(true);f.until_sleep();
  assert(f.measurements==1&&std::isfinite(f.temp));assert(f.reports==0);
  assert(voltmeter_schedule.next_ms==started+minutes*60000ULL);
  assert(voltmeter_schedule.measurement_ms==started+MEASURE_MS);
  assert(esphome::setting_writes==writes);
 }
 // Real deep-sleep/reboot boundaries: playback ends before sleep; RTC resumes the
 // phase. One second of modeled ROM/startup overhead is charged on each wake.
 for(auto severity:{Alarm::WARNING,Alarm::CRITICAL}) {
  reset_fixture();const float v=severity==Alarm::WARNING?11.8f:10.0f;seed_alarm(severity,v);
  const auto alarm_started=fake_ms;uint64_t last_measurement=fake_ms;unsigned total_beeps=0,measurements=0;
  std::vector<uint64_t> onsets;
  const auto writes=esphome::setting_writes;
  for(int cycle=0;cycle<500;++cycle) {
   RuntimeFixture f;f.supply=v;f.until_sleep();
   assert(!f.sound&&f.reports==0);
   total_beeps+=f.beep_on.size();measurements+=f.measurements;
   const size_t stride=severity==Alarm::CRITICAL?2:1;
   for(size_t i=0;i<f.beep_on.size();i+=stride)onsets.push_back(f.beep_on[i]);
   for(auto when:f.measured_at){assert(when-last_measurement<=30000);last_measurement=when;}
   for(size_t i=0;i<f.beep_on.size();++i) {
    assert(i<f.beep_off.size());assert(f.beep_off[i]-f.beep_on[i]==150);
    if(severity==Alarm::CRITICAL&&i%2==1)assert(f.beep_on[i]-f.beep_on[i-1]==300);
   }
   assert(voltmeter_battery_state.low);
   assert(voltmeter_battery_state.critical==(severity==Alarm::CRITICAL));
   auto delay=remaining_ms(voltmeter_schedule,fake_ms);fake_ms+=delay+1000;
  }
  const auto repetitions=(fake_ms-alarm_started)/(severity==Alarm::CRITICAL?3000:5000);
  assert(total_beeps>=(repetitions>2?repetitions-2:0)*(severity==Alarm::CRITICAL?2u:1u));
  const uint64_t period=severity==Alarm::CRITICAL?3000:5000;
  assert(onsets.size()>100);
  for(size_t i=1;i<onsets.size();++i){
   const auto spacing=onsets[i]-onsets[i-1];
   assert(spacing>=period-1000&&spacing<=period+1000);
   const auto expected=onsets.front()+i*period;
   // The modeled one-second wake overhead may delay a cycle, but does not
   // accumulate: all onsets remain within one second of the anchored phase.
   assert(onsets[i]>=expected&&onsets[i]-expected<=1000);
  }
  assert(measurements>10);assert(esphome::setting_writes==writes);
 }
 // A short wake without saved Wi-Fi performs a fresh measurement, holds display6s, and
 // neither starts Wi-Fi nor changes the independent reporting deadline.
 reset_fixture();initialize_schedule(voltmeter_schedule,voltmeter_battery_state,voltmeter_alarm_runtime,fake_ms,false,settings);
 voltmeter_schedule.next_ms=fake_ms+3600000;voltmeter_schedule.measurement_ms=fake_ms+MEASURE_MS;
 const auto phase=voltmeter_schedule.next_ms;RuntimeFixture manual(false,false,true);manual.until_sleep();
 assert(manual.measurements==1&&manual.reports==0&&fake_ms>=106600);
 assert(voltmeter_schedule.next_ms==phase&&esphome::wifi::wifi.enables==0);
 // A report becoming due during the six-second manual display remains queued
 // until the display is blank; manual operation still cannot postpone its phase.
 reset_fixture();seed_wifi();initialize_schedule(voltmeter_schedule,voltmeter_battery_state,voltmeter_alarm_runtime,fake_ms,false,settings);
 voltmeter_schedule.next_ms=fake_ms+1000;voltmeter_schedule.measurement_ms=fake_ms+MEASURE_MS;
 const auto expected_report_phase=voltmeter_schedule.next_ms+3600000;
 RuntimeFixture overlap(false,false,true);overlap.until_sleep();
 assert(overlap.reports==1&&!overlap.radio_display_overlap&&!overlap.radio_before_temperature);
 assert(overlap.samples_before_radio>0&&voltmeter_schedule.next_ms==expected_report_phase);
 // Safety sampling has priority over a six-second manual display. A newly due
 // monitor/confirmation deadline cannot be deferred until the LEDs blank.
 for(bool confirmation:{false,true}) {
  reset_fixture();seed_alarm(Alarm::WARNING,11.8f);
  RuntimeFixture urgent(false,false,true);urgent.supply=confirmation?10.45f:11.8f;
  const auto limit=fake_ms+2000;
  while(urgent.display_until==0&&fake_ms<limit)urgent.step();
  assert(urgent.display_until>fake_ms&&urgent.measurements==1);
  const auto display_end=urgent.display_until;
  if(confirmation)voltmeter_schedule.confirmation_ms=fake_ms+100;
  else voltmeter_schedule.monitor_ms=fake_ms+100;
  urgent.awake_for(1000);
  assert(urgent.measurements==2&&urgent.measured_at.back()<display_end);
  assert(urgent.display_until>fake_ms&&urgent.reports==0);
  if(confirmation)assert(voltmeter_battery_state.critical);
 }
 // Saving credentials while an acquisition is in flight queues the bounded
 // connection test instead of losing the user's request or rejecting the save.
 reset_fixture();seed_wifi();RuntimeFixture wifi_save(true);levels[5]=0;
 wifi_save.awake_for(12500);levels[5]=1;
 assert(wifi_save.runtime.action("report"));wifi_save.step();
 const auto before_save_measurement=wifi_save.measurements;
 assert(wifi_save.runtime.action("wifi_saved"));
 wifi_save.awake_for(20000);
 assert(wifi_save.measurements>before_save_measurement);
 assert(wifi_save.runtime.status().find("Wi-Fi failed")!=std::string::npos);
 // Critical confirmation triggers one exceptional fresh report, without moving
 // normal reporting. Repeated failed connections do not create a radio loop.
 reset_fixture();seed_wifi();seed_alarm(Alarm::WARNING,23.6f,24);
 auto report_phase=voltmeter_schedule.next_ms;voltmeter_schedule.monitor_ms=fake_ms;
 RuntimeFixture critical(false,true);critical.supply=20.8f;critical.until_sleep();
 // First qualifying critical reading has not yet confirmed. Wake at its deadline.
 assert(!voltmeter_battery_state.critical);fake_ms=voltmeter_schedule.confirmation_ms;
 RuntimeFixture confirm(false,true);confirm.supply=20.8f;confirm.until_sleep();
 assert(voltmeter_battery_state.critical&&confirm.reports==1&&confirm.samples_before_radio>0);
 assert(voltmeter_schedule.next_ms==report_phase);
 assert(confirm.runtime.status().find("Wi-Fi failed")!=std::string::npos);
 const auto radio_starts=esphome::wifi::wifi.enables;
 for(int i=0;i<30;++i){fake_ms+=remaining_ms(voltmeter_schedule,fake_ms);RuntimeFixture next(false,true);next.supply=20.8f;next.until_sleep();}
 assert(esphome::wifi::wifi.enables==radio_starts);
 // A Critical event below the radio floor is retained as a pending report.
 // When supply rises above10.4V but remains below11.2V clearing, one bounded
 // exceptional attempt runs on the next monitor sample, without shifting phase.
 reset_fixture();seed_wifi();seed_alarm(Alarm::CRITICAL,10.0f);
 voltmeter_alarm_runtime.exceptional=true;voltmeter_schedule.monitor_ms=fake_ms;
 const auto deferred_phase=voltmeter_schedule.next_ms;
 RuntimeFixture below_floor;below_floor.supply=10.0f;below_floor.until_sleep();
 assert(below_floor.reports==0&&voltmeter_alarm_runtime.exceptional&&voltmeter_battery_state.critical);
 fake_ms=voltmeter_schedule.monitor_ms;
 RuntimeFixture radio_recovery;radio_recovery.supply=10.6f;radio_recovery.until_sleep();
 assert(radio_recovery.reports==1&&voltmeter_battery_state.critical&&!voltmeter_alarm_runtime.exceptional);
 assert(voltmeter_schedule.next_ms==deferred_phase);
 // Unknown measurements preserve a confirmed alarm and bounded retry state. The
 // last valid supply permits sound; invalid data is not published as an old value.
 reset_fixture();seed_alarm(Alarm::CRITICAL,10.0f);voltmeter_schedule.monitor_ms=fake_ms;
 unsigned beeps=0,bad_samples=0;
 for(int i=0;i<40;++i){RuntimeFixture f;f.supply=NAN;f.until_sleep();beeps+=f.beep_on.size();bad_samples+=f.measurements;assert(voltmeter_battery_state.critical);assert(!std::isfinite(f.published));fake_ms+=remaining_ms(voltmeter_schedule,fake_ms);}
 assert(beeps>=20&&bad_samples<20&&voltmeter_alarm_runtime.invalid_retries==3);
 assert(!voltmeter_alarm_runtime.valid&&std::isfinite(voltmeter_alarm_runtime.last_voltage));
 // Entirely fresh state after full power loss: an earlier critical alarm cannot
 // survive through the RTC-validity boundary or create a permanent false alarm.
 RuntimeFixture power(true);power.supply=12.8f;power.until_sleep();
 assert(!voltmeter_battery_state.low&&!voltmeter_battery_state.critical&&power.beep_on.empty());
 // A single low excursion followed by recovery at accelerated confirmation never
 // activates local or HA alarm states.
 reset_fixture();RuntimeFixture first(true);first.supply=10;first.until_sleep();assert(!voltmeter_battery_state.low);
 fake_ms=voltmeter_schedule.confirmation_ms;RuntimeFixture transient;transient.supply=12.8f;transient.until_sleep();
 assert(!voltmeter_battery_state.low&&!voltmeter_battery_state.critical&&transient.beep_on.empty());
 std::cout<<"PASS extended production runtime: all reporting intervals; independent30-minute measurement phase;500 Warning and500 Critical deep-sleep/reboot cycles;150ms/150ms pulse timings;3s/5s onset phase has<=1s nonaccumulating modeled boot jitter;<=30s active measurements with1s wake overhead;offline manual fresh display/no radio/no phase shift;urgent alarm sampling bypasses pendingdisplay;Wi-Fi-save queues during acquisition;exceptional Critical report with bounded Wi-Fi failure/no retry storm and deferred attempt after radio-floor recovery;invalid-data alarm persistence/bounded retries;cold reset and transient rejection. Host IO/clock mocks, not physical timing or electrical qualification.\n";
}
