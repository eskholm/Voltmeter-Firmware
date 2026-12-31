#include <sys/time.h>
unsigned long long fake_ms=1000;
extern "C" int gettimeofday(timeval *tv,void *) noexcept {tv->tv_sec=fake_ms/1000;tv->tv_usec=(fake_ms%1000)*1000;return 0;}
#include "consumer_runtime.h"
#include <cassert>
#include <iostream>
#include <vector>
using namespace voltmeter;
struct Fixture {
 ConsumerRuntime runtime;float input=12.8f,voltage=NAN,temp=NAN;bool sound{},station{},ha{},sleeping{},usb{};unsigned samples{},reports{},starts{},labels{};
 std::vector<uint64_t> rising;bool previous_sound{};
 Fixture(bool cold=true) {
  levels[5]=1;reset_reason=cold?ESP_RST_POWERON:ESP_RST_DEEPSLEEP;wake_cause=0;
  auto &io=runtime.io;
  io.adc=[this](){++samples;return input;};io.voltage=[this](){return voltage;};io.temperature=[this](){return temp;};
  io.isolate=[](bool){};io.beep=[this](bool v){sound=v;if(v&&!previous_sound)rising.push_back(fake_ms);previous_sound=v;};io.led=[](bool){};
  io.temperature_start=[this](){temp=2;};io.temperature_stop=[](){};io.temperature_pending=[](){return false;};
  io.display=[](float){};io.display_off=[](){};io.display_pending=[](){return false;};io.show_configuration=[](){};io.show_status=[](const std::string&){};
  io.station=[this](){return station;};io.subscribed=[this](){return ha;};io.usb_connected=[this](){return usb;};
  io.publish=[this](float v,bool,bool,bool,uint32_t){voltage=v;};io.publish_report=[this](uint32_t){++reports;};io.publish_label=[this](const std::string&){++labels;};io.sleep=[this](){sleeping=true;};
  voltmeter_start_guard();runtime.begin();
 }
 void run(uint64_t ms){const auto end=fake_ms+ms;for(;fake_ms<end;fake_ms+=10)runtime.tick();}
};
int main() {
 // Persistence migration from implicit legacy defaults; unrelated keys untouched.
 esphome::records[123]={1,2,3};assert(!load_settings());assert(settings.warning12==12000&&settings.audible==1&&esphome::setting_writes==0);
 auto cfg=settings;cfg.warning12=12500;cfg.critical12=11000;cfg.warning24=25000;cfg.critical24=22000;cfg.report_minutes=15;std::strcpy(cfg.name,"Car A");
 assert(save_settings(cfg));int writes=esphome::setting_writes;assert(save_settings(cfg)&&esphome::setting_writes==writes);settings={};assert(load_settings()&&equal_settings(settings,cfg));assert(esphome::records[123]==std::vector<unsigned char>({1,2,3}));
 for(int n:{1,15,30,60,120,240,720,1440})assert(supported_interval(n));
 for(int n:{0,14,31,61,1441})assert(!supported_interval(n));
 auto invalid=cfg;invalid.critical12=invalid.warning12-100;assert(!save_settings(invalid));invalid=cfg;invalid.warning24=40000;assert(!save_settings(invalid));invalid=cfg;invalid.audible=2;assert(!save_settings(invalid));
 esphome::save_fail=true;auto different=cfg;different.audible=0;assert(!save_settings(different)&&settings.audible);esphome::save_fail=false;
 auto saved=esphome::records[SETTINGS_KEY];esphome::records[SETTINGS_KEY][12]^=4;assert(!load_settings());assert(settings.warning12==12000);esphome::records[SETTINGS_KEY]=saved;assert(load_settings());
 uint16_t mv{};assert(parse_voltage("12.65",mv)&&mv==12650);for(auto v:{"nan","inf","12.999","-1","12x","","40.01"})assert(!parse_voltage(v,mv));
 settings={};esphome::records.erase(SETTINGS_KEY);
 // Both profiles, consecutive confirmation, hysteresis, invalid preservation.
 for(float nominal:{12.f,24.f}){
  settings.mode=static_cast<uint8_t>(nominal);
  Schedule s;PolicyState p;AlarmRuntime r;Pattern pattern;const float k=nominal/12;
  initialize_schedule(s,p,r,1000,false,settings);
  auto d=measured(s,p,r,1000,11.8f*k,nominal,settings);assert(!d.low&&s.confirmation_ms==11000);
  d=measured(s,p,r,11000,11.8f*k,nominal,settings);assert(d.low&&!d.critical);
  assert(sound_tick(s,p,r,pattern,11000,settings));assert(!sound_tick(s,p,r,pattern,11150,settings));
  assert(!sound_tick(s,p,r,pattern,15999,settings));assert(sound_tick(s,p,r,pattern,16000,settings));
  measured(s,p,r,17000,10.4f*k,nominal,settings);measured(s,p,r,27000,10.4f*k,nominal,settings);assert(p.critical&&r.exceptional);
  for(unsigned n=0;n<10000;++n){auto start=27000ULL+n*3000;assert(sound_tick(s,p,r,pattern,start,settings));assert(!sound_tick(s,p,r,pattern,start+150,settings));assert(sound_tick(s,p,r,pattern,start+300,settings));assert(!sound_tick(s,p,r,pattern,start+450,settings));}
  auto t=30030000ULL;measured(s,p,r,t,11.2f*k,nominal,settings);assert(!p.critical&&p.low);assert(sound_tick(s,p,r,pattern,t,settings));
  auto muted=settings;muted.audible=0;assert(!sound_tick(s,p,r,pattern,t+10,muted));assert(p.low);assert(sound_tick(s,p,r,pattern,t+20,settings));
  for(int i=0;i<8;++i)measured(s,p,r,t+1000+i*2000,NAN,nominal,settings);
  assert(p.low&&r.invalid_retries==3&&s.confirmation_ms==0);assert(std::isfinite(r.last_voltage));
  measured(s,p,r,t+30000,12.4f*k,nominal,settings);assert(!p.low&&!p.critical&&!sound_tick(s,p,r,pattern,t+30000,settings));
 }
 settings.mode=12;
 // A single transient does not latch, invalid readings break confirmation.
 Schedule s;PolicyState p;AlarmRuntime r;initialize_schedule(s,p,r,1000,false,settings);
 measured(s,p,r,1000,10,12,settings);measured(s,p,r,11000,NAN,12,settings);measured(s,p,r,13000,10,12,settings);assert(!p.critical);measured(s,p,r,23000,12.8f,12,settings);assert(!p.low&&!p.critical);
 auto phase=s.next_ms;for(unsigned i=1;i<20;++i)accept_manual(s,1000+i*5000,true,true);assert(s.next_ms==phase);
 for(int n:{1,15,30,60,120,240,720,1440}){s.interval_ms=n*60000UL;s.next_ms=1000;consume_report(s,1000);assert(s.next_ms==1000+n*60000ULL);}
 // Actual runtime: cold/timer samples, radio failure, repeating alarms, portal mutation.
 esphome::wifi::SavedWifiSettings wifi{};std::strcpy(wifi.ssid,"home");std::strcpy(wifi.password,"password");auto pref=esphome::global_preferences->make_preference<esphome::wifi::SavedWifiSettings>(88491487UL,true);pref.save(&wifi);auto configured=settings;configured.mode=12;settings.mode=0;assert(save_settings(configured));writes=esphome::setting_writes;
 Fixture f;f.input=11.8f;f.run(900);assert(f.samples==3&&std::isfinite(f.temp)&&!voltmeter_battery_state.low);assert(f.reports==1);
 f.run(11000); // radio fails, accelerated confirmation is not postponed to30min
 f.run(1300);assert(voltmeter_battery_state.low&&f.rising.size()>=1);
 f.run(20000);assert(f.rising.size()>=4);assert(esphome::setting_writes==writes);
 f.input=10.0f;f.run(70000);assert(voltmeter_battery_state.critical);assert(!supply_allows_transmit(10.f));assert(f.rising.size()>15); // local sound below radio floor
 f.input=12.8f;f.run(31000);assert(!voltmeter_battery_state.low&&!voltmeter_battery_state.critical&&!f.sound);
 auto rtcseq=voltmeter_alarm_runtime.sequence;Fixture resume(false);assert(voltmeter_alarm_runtime.sequence==rtcseq);Fixture power(true);assert(voltmeter_alarm_runtime.sequence==0&&!voltmeter_battery_state.low);
 // RTC alarm wakeups restore the confirmed state without radio or another sample.
 fake_ms=1000000;settings={};settings.mode=12;voltmeter_schedule={};voltmeter_battery_state={};voltmeter_alarm_runtime={};
 initialize_schedule(voltmeter_schedule,voltmeter_battery_state,voltmeter_alarm_runtime,fake_ms,false,settings);
 measured(voltmeter_schedule,voltmeter_battery_state,voltmeter_alarm_runtime,fake_ms,11.8f,12,settings);
 measured(voltmeter_schedule,voltmeter_battery_state,voltmeter_alarm_runtime,fake_ms+10000,11.8f,12,settings);
 fake_ms+=10000;consume_report(voltmeter_schedule,fake_ms);
 for(int i=0;i<50;++i){Fixture wake(false);wake.input=11.8f;wake.run(900);assert(wake.rising.size()==1&&wake.sleeping&&wake.reports==0);fake_ms=voltmeter_schedule.beep_ms;}
 // Both configurable profiles remain independent of software mode selection.
 auto modified=settings;modified.warning12=12600;modified.critical12=11500;modified.warning24=26000;modified.critical24=23000;
 assert(valid_settings(modified));PolicyState independent;assert(!decide(12.5f,12,independent,modified).low);assert(decide(12.5f,12,independent,modified).low);
 assert(!decide(25.5f,24,independent,modified).low);assert(decide(25.5f,24,independent,modified).low);
 // A held button enters a bounded setup session, never displays then sleeps at5s.
 // Already paired: an explicit test retains the normal short HA window.
 mark_ha_paired();assert(ha_paired());
 fake_ms=2000000;Fixture setup;setup.input=12.8f;levels[5]=0;setup.run(12500);assert(!setup.runtime.status().empty());
 assert(setup.runtime.action("test"));setup.station=true;setup.ha=false;setup.run(9000);assert(setup.runtime.status().find("Home Assistant subscription timed out")!=std::string::npos);
 assert(setup.runtime.action("report"));auto deadline=voltmeter_schedule.next_ms;setup.ha=true;setup.run(3000);assert(voltmeter_schedule.next_ms==deadline);assert(setup.runtime.status().find("subscription succeeded")!=std::string::npos);
 auto mute=settings;mute.audible=0;assert(portal_service.save(mute));assert(!setup.sound);assert(setup.runtime.action("defaults"));assert(settings.audible&&voltmeter_has_saved_wifi());
 assert(setup.runtime.action("buzzer"));setup.run(10);assert(setup.sound);setup.run(160);assert(!setup.sound);
 setup.run(300000);assert(setup.sleeping);assert(!setup.runtime.action("report"));
 std::cout<<"PASS actual consumer settings/store/policy/runtime: independent profiles, CRC/default migration/no periodic writes, all intervals and RTC phase, accelerated two-sample confirmation, invalid bounded retries,10000 critical repetitions, warning/critical transitions, mute/re-enable, local8V vs radio10.4V, cold/deep-sleep state, actual bounded Wi-Fi failure and recovery. Host IO mocks; no physical timing/current claims.\n";
}
