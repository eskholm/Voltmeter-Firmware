// Compile with the same host fixtures as tests/test_consumer_extended.cpp.
// Use the actual runtime, scheduler, settings store and guard with emulated IO.
#include <sys/time.h>
unsigned long long fake_ms=100000;
extern "C" int gettimeofday(timeval *tv,void *) noexcept {
  tv->tv_sec=fake_ms/1000; tv->tv_usec=(fake_ms%1000)*1000; return 0;
}
#include <cassert>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>
#include <utility>
#include <algorithm>
#include "esp_timer.h"
using Instant=uint64_t;
std::vector<std::pair<Instant,Instant>> arms;
int track_guard(esp_timer_handle_t h, uint64_t us) {
  arms.emplace_back(fake_ms,us);
  return esp_timer_start_once(h,us);
}
#define esp_timer_start_once track_guard
#include "consumer_runtime.h"
#include "bthome.h"
#undef esp_timer_start_once
using namespace voltmeter;

static auto &radio=esphome::wifi::wifi;
static auto &nvs=esphome::records;
static void reset(bool fresh=true) {
  if(fresh) {
    nvs.clear();esphome::setting_writes=0;esphome::sync_count=0;fake_ms=100000;
    voltmeter_show_events=0;hw={};radio_mode=RadioMode::BOTH;
  }
  settings={}; esphome::save_fail=esphome::sync_fail=false;
  radio={}; levels.clear(); levels[5]=1; arms.clear(); guard_us=0;
  voltmeter_initial_portal_attempted=false; voltmeter_report_sequence=0;
  voltmeter_schedule={}; voltmeter_battery_state={}; voltmeter_alarm_runtime={};
  portal_service={};
}
static void save_wifi() {
  esphome::wifi::SavedWifiSettings s{};
  std::strcpy(s.ssid,"pair-test");std::strcpy(s.password,"pair-test-pass");
  auto pref=esphome::global_preferences->make_preference<esphome::wifi::SavedWifiSettings>(88491487UL,true);
  assert(pref.save(&s));assert(esphome::global_preferences->sync());assert(voltmeter_has_saved_wifi());
}
static void configure_battery() {
  auto cfg=settings;cfg.mode=12;assert(save_settings(cfg));
}
static std::string ha_label(int minutes) {
  assert(minutes>0 && minutes<=15);
  return "HA"+std::string(minutes<10?"0":"")+std::to_string(minutes);
}
struct Device {
  ConsumerRuntime rt;
  bool station=false,ha=false,sleeping=false,usb;
  float supply=12.8f,voltage=NAN;
  std::string shown;
  std::vector<std::pair<Instant,std::string>> log;
  int reports=0,closes=0;
  explicit Device(bool cold=true, bool connected_usb=true, bool pending_ota=false):usb(connected_usb) {
    reset_reason=cold?ESP_RST_POWERON:ESP_RST_DEEPSLEEP;wake_cause=0;levels[5]=1;
    auto &io=rt.io;
    io.pending_boot=[pending_ota](){return pending_ota;};
    io.adc=[this](){return supply;};
    io.voltage=[this](){return voltage;};io.temperature=[](){return 18.f;};
    io.isolate=[](bool){};io.beep=[](bool){};io.led=[](bool){};
    io.temperature_start=[](){};io.temperature_stop=[](){};io.temperature_pending=[](){return false;};
    io.display=[this](float){screen("V");};io.display_off=[this](){screen("");};
    io.display_pending=[](){return false;};io.show_configuration=[this](){screen("CFG");};
    io.show_status=[this](const std::string &value){screen(value);};
    io.station=[this](){return station;};io.subscribed=[this](){return ha;};io.usb_connected=[this](){return usb;};
    io.publish=[this](float v,bool valid,bool,bool,uint32_t){voltage=valid?v:NAN;};
    io.publish_report=[this](uint32_t){++reports;};io.publish_label=[](const std::string&){};
    io.publish_mode=[](){};io.sleep=[this](){sleeping=true;};
    voltmeter_start_guard();rt.begin();assert(shown==(cold?"InIt":""));
    portal_service.close=[this](){++closes;};
  }
  void screen(std::string s) {if(s!=shown){shown=s;log.emplace_back(fake_ms,s);}}
  void step(){
    assert(!sleeping);
    assert(!arms.empty() && fake_ms<arms.back().first+arms.back().second/1000);
    rt.tick();fake_ms+=10;
  }
  void run(Instant duration){auto end=fake_ms+duration;while(fake_ms<end)step();}
  void to_sleep(Instant limit=10000){auto end=fake_ms+limit;while(!sleeping&&fake_ms<end)step();assert(sleeping);}
  Instant wait_for(const std::string &s,Instant limit=5000) {
    auto end=fake_ms+limit;while(shown!=s&&!sleeping&&fake_ms<end)step();
    if(shown!=s)std::cerr<<"Expected "<<s<<" at "<<fake_ms<<" saw "<<shown<<" status "<<rt.status()<<'\n';
    assert(shown==s);return log.back().first;
  }
  void expect_badge(std::string value,Instant start) {
    while(fake_ms<start+2990) { assert(shown==value); step(); }
    assert(shown==value);
    to_sleep(1100);
    assert(fake_ms>=start+3000 && fake_ms<=start+3300 && !radio.enabled);
  }
  void open_setup(){
    supply=NAN;wait_for("CFG");run(4000);
    assert(shown=="CFG"&&radio.enabled&&guard_us==310000000ULL);
  }
  Instant start_from_cfg(const char* action) {
    open_setup();save_wifi();assert(rt.action(action));wait_for("Conn");
    assert(!ha_paired());run(1500);station=true;
    const auto joined=wait_for("HA15");
    assert(guard_us>=910000000ULL&&arms.back().first==joined);
    assert(closes==1);assert(!rt.action("buzzer"));assert(!ha_paired());assert(radio.enabled);
    return joined;
  }
};
static void entire_window() {
  reset();Device d;
  auto joined=d.start_from_cfg("wifi_saved");const auto arm_count=arms.size();
  auto writes=esphome::setting_writes;
  for(int m=15;m>0;--m) {
    const auto boundary=joined+static_cast<Instant>(16-m)*60000;
    while(fake_ms<boundary) {assert(d.shown==ha_label(m));d.step();}
    assert(d.shown==ha_label(m)&&radio.enabled&&arms.size()==arm_count&&!ha_paired());
    d.step();assert(d.shown==(m==1?"Err2":ha_label(m-1)));
  }
  assert(d.log.back().first==joined+900000);
  assert(esphome::setting_writes==writes&&!ha_paired());
  d.expect_badge("Err2",joined+900000);
  std::cout<<"PASS 15-minute window measured from station join, HA15..HA01, one guard, 5-minute AP cutoff bypassed, Err2 and sleep without pairing.\n";
}
static void pair_and_reboot(const char* action) {
  reset();Device d;
  auto joined=d.start_from_cfg(action);
  while(fake_ms<joined+895000)d.step();
  assert(!ha_paired()&&d.shown=="HA01"&&radio.enabled);
  auto before=nvs;int writes=esphome::setting_writes;int syncs=esphome::sync_count;
  d.ha=true;auto connected=d.wait_for("donE");assert(ha_paired());d.expect_badge("donE",connected);
  assert(esphome::setting_writes==writes+1&&esphome::sync_count>syncs);
  for(auto &old:before)assert(nvs.at(old.first)==old.second);
  assert(nvs.size()==before.size()+1);
  reset(false);assert(ha_paired());assert(voltmeter_has_saved_wifi());
  Device again;again.station=true;
  const auto started=fake_ms;again.to_sleep(12000);
  assert(fake_ms>=started+6000 && again.reports==1 && esphome::setting_writes==writes+1);
  assert(guard_us==40000000ULL);
  std::cout<<"PASS "<<action<<" late subscription, durable marker without unrelated writes, short subsequent cold report.\n";
}
static void timed_report(bool paired,bool cold,bool usb,bool success) {
  reset();configure_battery();save_wifi();if(paired)mark_ha_paired();
  assert(ha_paired()==paired);
  auto writes=esphome::setting_writes;
  Device d(cold,usb);
  while(!d.reports&&fake_ms<102000)d.step();
  assert(d.reports==1);d.station=true;
  const auto joined=fake_ms;d.step();
  while(fake_ms<joined+6000) {assert(radio.enabled);d.step();}
  assert(radio.enabled&&ha_paired()==paired); d.ha=success;
  d.step();
  if(!success){
    assert(d.rt.status().find("timed out (6 seconds)")!=std::string::npos);
    while(fake_ms<joined+6250){assert(radio.enabled);d.step();}
    d.step();assert(!radio.enabled);
  }
  if(!d.sleeping)d.to_sleep(4000);
  assert(!radio.enabled&&guard_us==40000000ULL);
  assert(ha_paired()==(paired||success));
  assert(esphome::setting_writes==writes+int(success&&!paired));
  if(!success)assert(fake_ms==joined+(cold?9010:6260));
}
static void cold_saved_usb() {
  reset();configure_battery();save_wifi();Device d;d.supply=NAN;
  d.wait_for("Conn");d.station=true;d.wait_for("HA15");d.run(310000);assert(d.shown=="HA10");
  assert(radio.enabled&&!ha_paired()&&guard_us>=910000000ULL);
  const auto guard_count=arms.size();
  levels[5]=0;d.run(250);levels[5]=1;d.run(300);
  assert(arms.size()==guard_count&&d.shown=="HA10"&&radio.enabled);
  levels[5]=0;d.run(9990);assert(d.shown!="CFG");d.wait_for("CFG",1000);levels[5]=1;
  d.run(4000);assert(d.shown=="CFG"&&radio.enabled&&guard_us==310000000ULL&&!ha_paired());
  assert(d.rt.action("buzzer"));d.run(1000);
  std::cout<<"PASS cold USB with stored Wi-Fi/no battery and 10 s SHOW returns to CFG.\n";
}
static void wifi_fail() {
  reset();Device d;d.open_setup();save_wifi();assert(d.rt.action("wifi_saved"));auto start=d.wait_for("Conn");
  int resume_count=0;
  portal_service.resume=[&](){assert(d.shown=="CFG");++resume_count;return true;};
  auto err=d.wait_for("Err1",14000);assert(err-start>=12000&&!ha_paired());
  while(fake_ms<err+3000){assert(d.shown=="Err1");d.step();}
  d.step();assert(d.shown=="CFG"&&radio.enabled);
  assert(resume_count==1);
  const auto expiry=arms.back().first+arms.back().second/1000;
  const auto portal_start=d.log.at(1).first;
  std::cout<<"Restored CFG guarded for "<<expiry-portal_start<<" ms from start, CFG deadline 300000 ms.\n";
  assert(expiry>portal_start+300000);
  d.to_sleep(301000);assert(!radio.enabled&&!ha_paired());
  std::cout<<"PASS first Wi-Fi failure shows Err1 with no pairing marker; CFG restored and guard covers remaining window.\n";
}
static void pairing_wifi_loss(){
  reset();Device d;d.start_from_cfg("wifi_saved");d.run(60000);d.station=false;
  auto err=d.wait_for("Err1");d.expect_badge("Err1",err);assert(!ha_paired());
  std::cout<<"PASS station lost during initial pairing, no marker.\n";
}
static void supply_during_pairing(){
  reset();Device d;d.start_from_cfg("wifi_saved");
  d.supply=12.8f;d.usb=false;d.run(31200);
  assert(radio.enabled && d.shown=="HA15" && d.voltage==12.8f);
  d.supply=9.f;d.run(28500);assert(radio.enabled);
  d.to_sleep(2500);assert(!radio.enabled && !ha_paired());
  std::cout<<"PASS 30-second supply checks remain active during pairing; low input stops radio without USB.\n";
}
static void cfg_timeout(){
  reset();Device d;d.open_setup();const auto shown=d.log.back().first;
  while(fake_ms<shown+299900)d.step();
  assert(radio.enabled&&d.shown=="CFG"&&!ha_paired());
  d.to_sleep(2000);assert(fake_ms>=shown+300000&&!radio.enabled);
  std::cout<<"PASS idle CFG stays visible and still closes after five minutes.\n";
}
static void late_save() {
  reset();Device d;d.open_setup();const auto shown=d.log.back().first;
  while(fake_ms<shown+299800)d.step();
  save_wifi();assert(d.rt.action("wifi_saved"));d.wait_for("Conn");
  assert(d.closes==1);
  d.run(11500);d.station=true;d.wait_for("HA15");
  d.run(10000);assert(!ha_paired());d.ha=true;
  const auto done=d.wait_for("donE");d.expect_badge("donE",done);
  assert(ha_paired());std::cout<<"PASS Wi-Fi save 200 ms before CFG deadline completes and pairs.\n";
}
static void paired_manual_test() {
  reset();save_wifi();assert(mark_ha_paired());Device d;d.supply=NAN;
  levels[5]=0;d.wait_for("CFG",11000);levels[5]=1;d.run(3900);
  assert(d.rt.action("test"));d.wait_for("Conn");d.station=true;
  const auto joined=d.wait_for("HA");
  assert(guard_us==310000000ULL);
  const auto err=d.wait_for("Err2",7000);assert(err==joined+6000);
  const auto restored=d.wait_for("CFG");assert(restored==err+3000);
  assert(radio.enabled&&ha_paired());assert(d.rt.action("done"));
  d.to_sleep(2000);assert(!radio.enabled);
  std::cout<<"PASS paired manual test from USB: 6 s, Err2, CFG restored, Done closes.\n";
}
static void charger_startup_display(){
  for(bool host:{false,true}){
    reset();configure_battery();save_wifi();assert(mark_ha_paired());
    Device d(true,host);d.supply=NAN;d.rt.io.input_near_zero=[](){return true;};
    auto conn=d.wait_for("Conn");d.station=d.ha=true;
    d.run(100);assert(d.rt.edit_radio("Both"));  // No display delay in HA.
    auto ha=d.wait_for("HA");auto done=d.wait_for("donE");auto off=d.wait_for("");
    assert(ha>=conn+500&&done>=ha+500&&off>=done+3000&&off<=done+3100);
    assert(d.log.size()==5&&d.log[0].second=="InIt"&&radio.enabled);
    d.ha=false;d.run(1000);d.ha=true;d.run(61000);
    assert(d.log.size()==5&&radio.enabled&&d.rt.edit_radio("Both"));
  }
  reset();configure_battery();save_wifi();assert(mark_ha_paired());
  Device failure(true,false);failure.supply=NAN;failure.rt.io.input_near_zero=[](){return true;};
  auto conn=failure.wait_for("Conn");auto err=failure.wait_for("Err1",12500);
  assert(err==conn+12000);failure.expect_badge("Err1",err);
  reset();configure_battery();save_wifi();
  Device late(true,false);late.supply=NAN;late.rt.io.input_near_zero=[](){return true;};
  late.wait_for("Conn");late.run(10000);assert(late.shown=="Conn");
  late.station=true;late.wait_for("HA");late.run(5500);assert(late.shown=="HA");
  esphome::save_fail=true;late.ha=true;late.wait_for("Err3");late.wait_for("");
  assert(radio.enabled&&!ha_paired());
  std::cout<<"PASS USB startup: readable InIt, Conn, HA, donE once, no delay to HA, Wi-Fi failure shows Err1.\n";
}
static void charger_interrupt_display(){
  reset();configure_battery();save_wifi();assert(mark_ha_paired());
  Device early(true,false);early.supply=NAN;early.rt.io.input_near_zero=[](){return true;};
  early.run(100);levels[5]=0;early.run(100);levels[5]=1;early.station=early.ha=true;
  early.run(3000);assert(radio.enabled);
  for(auto &entry:early.log)assert(entry.second!="Conn"&&entry.second!="HA"&&entry.second!="donE");
  for(bool remote:{false,true}){
    reset();configure_battery();save_wifi();assert(mark_ha_paired());
    Device d(true,false);d.supply=NAN;d.rt.io.input_near_zero=[](){return true;};
    d.wait_for("Conn");d.station=d.ha=true;d.run(100);
    if(remote)assert(d.rt.remote_show());
    else {levels[5]=0;d.run(100);levels[5]=1;}
    d.wait_for("V");d.run(5000);
    assert(d.shown=="V"&&radio.enabled);
    for(auto &entry:d.log)assert(entry.second!="donE"&&entry.second!="Err2");
  }
  std::cout<<"PASS physical and remote SHOW take priority over USB startup status.\n";
}
static void charger_power_on(){
  reset();configure_battery();save_wifi();assert(mark_ha_paired());
  Device d(true,false);d.supply=NAN;d.rt.io.input_near_zero=[](){return true;};
  bool web=false;
  portal_service.lan=[&](bool on){web=on;};
  const auto start=fake_ms;
  d.run(1500);assert(radio.enabled&&!web&&d.shown=="Conn");
  d.station=true;const auto joined=fake_ms;d.wait_for("HA");
  auto err=d.wait_for("Err2",6500);assert(err==joined+6000);
  auto off=d.wait_for("");assert(off>=err+3000&&off<=err+3100);
  d.run(290000);assert(web&&radio.enabled&&!d.ha);
  d.ha=true;d.run(100);assert(d.rt.edit_temperature(-1.f));
  assert(d.shown.empty());
  while(fake_ms<start+599900)d.step();
  assert(web&&radio.enabled&&!d.rt.begin_remote_update());
  d.to_sleep(3000);assert(fake_ms>=start+600000&&!radio.enabled&&!web);
  // Keep the RTC state across two real scheduler boundaries. An open input
  // must not renew the invalid-sample retry budget at every timer wake.
  for(int i=0;i<2;++i){
    const auto wait=remaining_ms(voltmeter_schedule,fake_ms);
    assert(wait>60000);fake_ms+=wait;
    portal_service={};radio={};
    Device timer(false,false);timer.supply=NAN;timer.rt.io.input_near_zero=[](){return true;};
    timer.to_sleep();assert(!radio.enables&&!timer.reports);
    assert(!voltmeter_schedule.confirmation_ms&&voltmeter_alarm_runtime.invalid_retries==3);
  }
  reset();Device fresh(true,false);fresh.rt.io.input_near_zero=[](){return true;};
  fresh.open_setup();const auto shown=fresh.log.back().first;
  while(fake_ms<shown+299900)fresh.step();
  assert(fresh.shown=="CFG"&&radio.enabled&&!fresh.rt.ble_setup_allowed());
  fresh.to_sleep(2000);assert(fake_ms>=shown+300000&&!radio.enabled);
  std::cout<<"PASS charger power-on: ten-minute LAN independent of HA, or five-minute CFG without Wi-Fi credentials.\n";
}
static void charger_setup(){
  reset();configure_battery();save_wifi();assert(mark_ha_paired());
  Device d(false,false);d.supply=NAN;d.rt.io.input_near_zero=[](){return true;};
  levels[5]=0;const auto start=d.wait_for("CFG",11000);levels[5]=1;d.run(3900);
  assert(d.shown=="CFG"&&radio.enabled&&!d.rt.ble_setup_allowed());
  auto cfg=settings;cfg.report_minutes=30;assert(portal_service.save(cfg));
  assert(d.rt.action("test"));d.wait_for("Conn");d.station=true;
  d.wait_for("HA");d.ha=true;d.wait_for("donE");d.wait_for("CFG");
  while(fake_ms<start+299900)d.step();
  assert(radio.enabled&&d.shown=="CFG"&&ha_paired());
  d.to_sleep(2000);assert(fake_ms>=start+300000&&!radio.enabled);
  reset(false);Device next(false,false);
  assert(settings.report_minutes==30&&ha_paired());
  std::cout<<"PASS charger without USB host: physical CFG, save, paired test and five-minute deadline.\n";
}
static void charger_show(){
  reset();configure_battery();save_wifi();assert(mark_ha_paired());
  Device d(false,false);d.supply=0.f;d.rt.io.input_near_zero=[](){return true;};
  bool web=false;
  portal_service.lan=[&](bool on){web=on;};
  d.rt.io.charging=[](bool on){assert(!on);};
  const auto start=fake_ms;
  levels[5]=0;d.run(100);levels[5]=1;d.run(1400);
  assert(radio.enabled&&!web);
  d.station=true;d.run(100);assert(web);
  d.ha=true;d.run(100);
  assert(!portal_service.update_power()&&!d.rt.remote_check_allowed()&&!d.rt.begin_remote_update());
  assert(d.rt.edit_threshold(&LegacyUserSettings::warning12,12.23f));
  while(fake_ms<start+599900)d.step();
  assert(web&&radio.enabled&&d.rt.status().find("\"voltage\":null")!=std::string::npos);
  d.to_sleep(3000);assert(fake_ms>=start+600000&&!radio.enabled&&!web);
  reset(false);Device next(false,false);
  assert(settings.warning12==12230&&ha_paired());
  std::cout<<"PASS charger SHOW: ten-minute LAN and HA controls, null voltage, no charging or OTA.\n";
}
static void charger_guards(){
  reset();reset_reason=ESP_RST_BROWNOUT;
  try{voltmeter_start_guard();assert(false);}catch(SleepEntered&){assert(!radio.enabled&&!radio.enables);}
  for(bool ota:{true,false}){
    reset();configure_battery();save_wifi();assert(mark_ha_paired());
    if(!ota)assert(save_radio_mode(RadioMode::BLE));
    Device d(true,false,ota);d.supply=NAN;d.rt.io.input_near_zero=[](){return true;};
    d.to_sleep();assert(!radio.enabled&&!radio.enables&&!d.reports);
  }
  // Neither physical SHOW nor an empty battery input suffices on its own.
  for(bool manual:{false,true}){
    reset();configure_battery();save_wifi();assert(mark_ha_paired());
    Device d(false,false);d.supply=NAN;
    d.rt.io.input_near_zero=[manual](){return !manual;};
    if(manual){levels[5]=0;d.run(100);levels[5]=1;}
    d.to_sleep();assert(!radio.enabled&&!radio.enables&&!d.reports);
  }
  for(float sample:{NAN,9.f}){
    reset();configure_battery();save_wifi();assert(mark_ha_paired());
    Device d(false,false);d.supply=NAN;d.rt.io.input_near_zero=[](){return true;};
    d.station=d.ha=true;
    levels[5]=0;d.run(100);levels[5]=1;d.run(1400);assert(radio.enabled);
    d.supply=sample;d.rt.io.input_near_zero=[](){return false;};
    d.to_sleep(63000);assert(!radio.enabled);
    reset();Device fresh(true,false);fresh.rt.io.input_near_zero=[](){return true;};
    fresh.open_setup();
    fresh.supply=sample;fresh.rt.io.input_near_zero=[](){return false;};
    fresh.to_sleep(31000);assert(!radio.enabled);
  }
  std::cout<<"PASS charger radio reset, BLE-only, timer and ADC guards, fresh faults stop LAN and CFG.\n";
}
static void charger_upload_gate(){
  reset();configure_battery();save_wifi();assert(mark_ha_paired());
  Device d(true,false);d.supply=NAN;d.rt.io.input_near_zero=[](){return true;};
  d.station=d.ha=true;d.run(1500);assert(radio.enabled&&!portal_service.update_power());
  d.supply=12.8f;d.rt.io.input_near_zero=[](){return false;};d.run(61000);
  assert(d.voltage==12.8f&&portal_service.update_power()&&!portal_service.display_code(1234));
  levels[5]=0;d.run(100);levels[5]=1;d.run(1500);
  assert(portal_service.display_code(1234)&&d.shown=="1234");
  std::cout<<"PASS connecting a battery after charger power-on does not authorize an upload PIN until physical SHOW.\n";
}
static void mark_failure() {
  reset();Device d;d.start_from_cfg("wifi_saved");
  auto before=nvs;esphome::save_fail=true;d.ha=true;
  auto err=d.wait_for("Err3");d.expect_badge("Err3",err);
  assert(nvs==before&&!ha_paired());
  std::cout<<"PASS failed marker write shows Err3 and leaves existing NVS untouched.\n";
}
static void show_controls(){
  reset();configure_battery();save_wifi();assert(mark_ha_paired());
  Device d(false,false);
  bool led=false,web=false;
  portal_service.lan=[&](bool enabled){web=enabled;};
  d.rt.io.led=[&](bool on){led=on;};
  levels[5]=0;d.run(100);levels[5]=1;d.run(900);
  assert(d.shown=="V"&&radio.enabled&&!led&&d.reports==1);
  auto phase=voltmeter_schedule.next_ms;
  d.station=true;d.run(1500);assert(!led&&web);
  d.ha=true;d.run(100);assert(led);
  auto writes=esphome::setting_writes;
  assert(!d.rt.edit_threshold(&LegacyUserSettings::critical12,11.9f));
  assert(!d.rt.edit_temperature(NAN)&&!d.rt.edit_temperature(10.1f));
  assert(esphome::setting_writes==writes);
  assert(d.rt.edit_threshold(&LegacyUserSettings::warning12,12.23f));
  assert(d.rt.edit_threshold(&LegacyUserSettings::critical24,21.6f));
  assert(d.rt.edit_temperature(-1.3f));
  assert(settings.warning12==12230&&settings.critical24==21600&&settings.critical12==10500);
  assert(temperature_tenths==-13&&esphome::setting_writes==writes+3);
  assert(d.rt.edit_temperature(-1.3f)&&esphome::setting_writes==writes+3);
  d.run(61800);assert(d.reports>=3&&led);
  d.ha=false;d.run(1000);assert(!led&&!d.rt.edit_temperature(2));
  d.ha=true;d.run(2000);assert(led);
  d.run(531000);assert(led&&radio.enabled);
  d.to_sleep(6000);assert(!web&&!led&&!radio.enabled&&voltmeter_schedule.next_ms==phase);
  assert(esphome::setting_writes==writes+3);
  reset(false);temperature_tenths=0;
  Device next(false,false);
  assert(settings.warning12==12230&&settings.critical24==21600&&temperature_tenths==-13);
  std::cout<<"PASS SHOW, HA LED and reconnect, timed sleep, persisted threshold and TMP112 edits, invalid writes, fixed phase.\n";
}
static void scheduled_controls(){
  reset();configure_battery();save_wifi();assert(mark_ha_paired());
  auto initial=settings;initial.report_minutes=1;assert(save_settings(initial));
  Device d(false,false);int published=0;
  d.rt.io.publish_settings=[&](){++published;};
  auto changed=settings;changed.report_minutes=30;
  assert(!d.rt.edit_settings(changed)); // Offline; no write, no new radio session.
  while(!d.reports&&fake_ms<102000)d.step();
  assert(d.reports==1&&radio.enabled);
  d.station=true;d.step();
  assert(!d.rt.edit_settings(changed)); // Wi-Fi alone does not permit native edits.
  const auto writes=esphome::setting_writes;
  d.ha=true;
  // HA can react to received states before the consumer loop marks network_==3.
  const auto edited=fake_ms;
  assert(d.rt.edit_settings(changed));
  assert(settings.report_minutes==30&&voltmeter_schedule.interval_ms==1800000&&voltmeter_schedule.next_ms==edited+1800000);
  assert(esphome::setting_writes==writes+1&&published>=3);
  d.step();d.run(1600);assert(radio.enabled&&!d.sleeping);
  const auto late=fake_ms;
  assert(d.rt.edit_temperature(-1.3f));
  assert(d.rt.edit_threshold(&LegacyUserSettings::warning12,12.12f));
  assert(d.rt.edit_charge_limit(&ChargeLimits::start12,13.75f));
  assert(!d.rt.edit_charge_limit(&ChargeLimits::stop12,14.f));
  assert(esphome::setting_writes==writes+4);
  d.run(1500);assert(radio.enabled&&!d.sleeping);
  // Leave the network without any long SHOW session and without resetting the report deadline.
  d.to_sleep(2500);assert(!radio.enabled&&fake_ms>=late+2000&&fake_ms<late+3000);
  assert(voltmeter_schedule.next_ms==edited+1800000&&d.reports==1);
  assert(!d.rt.edit_settings(initial)); // Even if the IO mock still indicates subscription, disconnect closed edits.
  reset(false);temperature_tenths=0;charge_limits={};
  Device next(false,false);
  assert(settings.report_minutes==30&&settings.warning12==12120&&temperature_tenths==-13&&charge_limits.start12==13750);
  assert(settings.critical12==initial.critical12&&settings.warning24==initial.warning24&&settings.audible==initial.audible);
  // No edits at all: apply only the short grace interval, then sleep without NVS writes.
  auto unchanged=esphome::setting_writes;
  while(!next.reports&&fake_ms<late+5000)next.step();
  assert(next.reports==1);next.station=next.ha=true;next.step();next.step();
  next.run(1800);assert(radio.enabled&&!next.sleeping);
  next.to_sleep(1500);assert(!radio.enabled&&esphome::setting_writes==unchanged);
  std::cout<<"PASS scheduled HA controls before and after the network state transition, persistent 30-minute schedule, write validation, short connected grace, no edits after disconnect.\n";
}
static void minute_reports(bool charging){
  reset();configure_battery();save_wifi();assert(mark_ha_paired());
  Device d(false,false);d.station=d.ha=true;
  std::vector<Instant> reports;
  d.rt.io.publish_report=[&](uint32_t){reports.push_back(fake_ms);};
  if(charging)d.supply=13.8f;
  else {levels[5]=0;d.run(100);levels[5]=1;}
  d.run(63000);
  assert(reports.size()==2&&settings.report_minutes==60);
  // Reproduce the observed five-second offset between SHOW and the HA edit.
  const auto edited=reports.back()+5000;
  while(fake_ms<edited)d.step();
  auto cfg=settings;cfg.report_minutes=1;assert(d.rt.edit_settings(cfg));
  d.run(195000);
  assert(reports.size()==5);
  for(size_t i=2;i<reports.size();++i){
    const auto gap=reports[i]-reports[i-1];
    assert(gap>=53000&&gap<=67000);
  }
  if(charging)d.supply=13.2f;
  d.to_sleep(charging?65000:350000);
  const auto next=voltmeter_schedule.next_ms;
  assert(next>fake_ms&&next<=fake_ms+60000&&(next-edited)%60000==0);
  std::cout<<"PASS one automatic report per minute during "<<(charging?"charging":"SHOW")<<", scheduled phase preserved on sleep.\n";
}
static void charging_session(int mode){
  reset();configure_battery();save_wifi();assert(mark_ha_paired());
  auto cfg=settings;cfg.mode=mode;cfg.report_minutes=15;assert(save_settings(cfg));
  Device d(true,false);const float scale=mode/12.f;
  bool active=false,led=false;
  d.rt.io.led=[&](bool on){led=on;};
  d.rt.io.charging=[&](bool on){active=on;};
  d.station=d.ha=true;d.supply=13.5f*scale;
  const auto writes=esphome::setting_writes;
  d.run(2000);assert(active&&led&&radio.enabled);
  d.supply=13.3f*scale;
  d.run(920000);assert(active&&led&&d.reports>=16&&radio.enables==1);
  assert(voltmeter_schedule.next_ms==1900000&&esphome::setting_writes==writes);
  d.supply=13.2f*scale;d.to_sleep(63000);
  assert(!active&&!led&&!radio.enabled);
  std::cout<<"PASS charging hysteresis and reports across 15-minute deadline, "<<mode<<" V.\n";
}
static void charge_controls(int mode){
  reset();save_wifi();assert(mark_ha_paired());
  auto cfg=settings;cfg.mode=mode;cfg.report_minutes=15;cfg.warning12=12110;
  assert(save_settings(cfg));const auto before=nvs;
  Device d(false,false);
  assert(charge_limits.start12==13500&&charge_limits.stop12==13200);
  assert(charge_limits.start24==27000&&charge_limits.stop24==26400);
  const auto start=mode==12?&ChargeLimits::start12:&ChargeLimits::start24;
  const auto stop=mode==12?&ChargeLimits::stop12:&ChargeLimits::stop24;
  const int enter=mode==12?13410:26810,leave=mode==12?13330:26660;
  bool active=false;int published=0;
  d.rt.io.charging=[&](bool on){active=on;};
  d.rt.io.publish_settings=[&](){++published;};
  d.supply=enter/1000.f;
  levels[5]=0;d.run(100);levels[5]=1;d.station=true;d.run(1800);
  assert(!active&&!d.rt.edit_charge_limit(start,d.supply));
  d.ha=true;d.run(200);
  assert(!d.rt.edit_charge_limit(start,NAN));
  assert(!d.rt.edit_charge_limit(stop,mode==12?10.39f:20.79f));
  assert(!d.rt.edit_charge_limit(start,mode==12?18.01f:36.01f));
  assert(!d.rt.edit_charge_limit(start,(charge_limits.*stop)/1000.f));
  assert(!d.rt.edit_charge_limit(stop,(charge_limits.*start)/1000.f+0.01f));
  esphome::save_fail=true;
  assert(!d.rt.edit_charge_limit(start,d.supply));
  esphome::save_fail=false;
  assert(nvs==before&&charge_limits.*start==(mode==12?13500:27000));
  const auto count=published;
  assert(d.rt.edit_charge_limit(stop,leave/1000.f));
  assert(d.rt.edit_charge_limit(start,d.supply));
  assert(published>=count+2&&charge_limits.*start==enter&&charge_limits.*stop==leave);
  if(mode==12)assert(charge_limits.start24==27000&&charge_limits.stop24==26400);
  else assert(charge_limits.start12==13500&&charge_limits.stop12==13200);
  for(const auto &old:before)assert(nvs.at(old.first)==old.second);
  assert(nvs.size()==before.size()+1&&nvs.count(CHARGE_LIMITS_KEY));
  const auto writes=esphome::setting_writes;
  assert(d.rt.edit_charge_limit(start,d.supply)&&esphome::setting_writes==writes);
  d.run(1500);assert(active); // Fresh sample at the new start, before the next minute.
  const auto reports=d.reports;
  assert(d.rt.edit_charge_limit(mode==12?&ChargeLimits::start24:&ChargeLimits::start12,
                                mode==12?27.25f:13.75f));
  d.run(1500);assert(active&&d.reports==reports); // Inactive profile stays independent.
  d.supply=(leave+10)/1000.f;d.run(60000);assert(active);
  d.supply=leave/1000.f;d.run(60000);assert(!active&&radio.enabled);
  const auto published_before=published;
  assert(!d.rt.edit_charge_limit(stop,enter/1000.f));
  assert(published>published_before&&charge_limits.*stop==leave);
  assert(d.rt.edit_threshold(&LegacyUserSettings::warning12,12.24f));
  reset(false);charge_limits={};
  Device next(true,false);next.station=next.ha=true;
  assert(settings.mode==mode&&settings.report_minutes==15&&settings.warning12==12240);
  assert(charge_limits.*start==enter&&charge_limits.*stop==leave);
  next.rt.io.charging=[&](bool on){active=on;};
  next.supply=enter/1000.f;next.run(2500);assert(active&&radio.enabled);
  next.supply=(enter-10)/1000.f;
  assert(next.rt.edit_charge_limit(stop,next.supply)); // Charging without SHOW.
  next.to_sleep(5000);assert(!active&&!radio.enabled);
  reset(false);charge_limits={};
  Device wake(false,false);
  assert(charge_limits.*start==enter&&charge_limits.*stop==enter-10);
  assert((mode==12?charge_limits.start24:charge_limits.start12)==(mode==12?27250:13750));
  // Corrupt pairs fall back to defaults without modifying other preferences.
  nvs[CHARGE_LIMITS_KEY]=std::vector<unsigned char>(sizeof(ChargeLimits),0);
  const auto unchanged=nvs;load_charge_limits();
  assert(nvs==unchanged&&charge_limits.start12==13500&&charge_limits.stop12==13200&&
         charge_limits.start24==27000&&charge_limits.stop24==26400);
  std::cout<<"PASS HA charging limits, active resample, hysteresis, persistence and invalid edits, "<<mode<<" V.\n";
}
static void show_to_charge(){
  reset();configure_battery();save_wifi();assert(mark_ha_paired());
  Device d(false,false);d.station=d.ha=true;
  levels[5]=0;d.run(100);levels[5]=1;d.run(2000);
  d.supply=14.1f;d.run(650000);assert(radio.enabled);
  d.supply=NAN;d.to_sleep(62000);assert(!radio.enabled);
  std::cout<<"PASS SHOW to charging, invalid voltage shuts down radio.\n";
}
static void firmware_window(){
  reset();configure_battery();save_wifi();assert(mark_ha_paired());
  Device d(true,false);d.station=d.ha=true;d.supply=14.1f;
  d.run(4500);assert(!portal_service.display_code(1111));
  levels[5]=0;d.run(100);levels[5]=1;d.run(1500);
  assert(portal_service.display_code(1234)&&d.shown=="1234");
  assert(!portal_service.display_code(5555));
  d.run(60100);assert(d.shown.empty());
  levels[5]=0;d.run(100);levels[5]=1;d.run(420000);
  assert(!portal_service.display_code(9999));
  std::cout<<"PASS physical SHOW gate, single code, inactive charging-only window, expiry and upload time margin.\n";
}
static void beacon_test(){
  auto payload=bthome_packet(0x12345678,12.75f,-2.5f,32.f,true,false,true);
  const std::vector<uint8_t> expected={0xd2,0xfc,0x44,0,0x78,2,6,0xff,2,0x80,0x0c,0x0c,0xce,0x31,
    0x15,1,0x16,0,0x26,1,0x3e,0x78,0x56,0x34,0x12};
  assert(payload==expected&&payload.size()+5<=31);
  assert(bthome_packet(1,12.75f,NAN,32.f,false,true,false).at(5)==0x0c);
  std::cout<<"PASS BTHome telemetry and missing ambient sample.\n";
}
static void radio_modes(){
  reset();configure_battery();save_wifi();assert(mark_ha_paired());
  assert(save_radio_mode(RadioMode::BLE));
  assert(!save_radio_mode(static_cast<RadioMode>(9)));
  auto initial=fake_ms;
  Device ble(true,false);ble.supply=14.1f;
  ble.to_sleep();assert(ble.reports==1&&!radio.enabled&&radio.enables==0);
  assert(fake_ms>=initial+2200&&radio_mode==RadioMode::BLE);
  // A SHOW wake temporarily connects to Wi-Fi even in BLE-only mode.
  reset(false);Device show(false,false);show.supply=12.8f;
  levels[5]=0;show.run(100);levels[5]=1;show.run(1500);
  show.station=show.ha=true;show.run(1500);
  assert(radio.enabled&&show.rt.edit_radio("Wi-Fi")&&!ble_enabled()&&wifi_enabled());
  assert(!show.rt.edit_radio("invalid"));
  assert(show.rt.status().find("\"radio_mode\":\"Wi-Fi\"")!=std::string::npos);
  show.run(1000);assert(show.rt.edit_radio("Both")&&ble_enabled()&&wifi_enabled());
  std::cout<<"PASS persisted radio selection, BLE-only scheduled report and bounded advertising, SHOW Wi-Fi and HA edits.\n";
}
static void ota_boot_display(bool subscribed){
  reset();configure_battery();save_wifi();assert(mark_ha_paired());
  Device d(true,false,true);d.supply=13.7f;
  d.run(1000);
  assert(d.shown.empty()&&radio.enabled&&d.reports==1);
  d.station=true;d.ha=subscribed;
  portal_service.updated();
  d.run(301000);
  assert(d.shown.empty()&&!d.sleeping&&radio.enabled&&d.reports==6);
  if(subscribed){
    assert(d.rt.remote_show());
    d.wait_for("V");assert(d.reports==7);
  }
  std::cout<<"PASS OTA boot clears InIt before Wi-Fi, minute reports continue with HA subscribed="<<subscribed<<".\n";
}
static void managed_ota_gate(){
  reset();configure_battery();save_wifi();assert(mark_ha_paired());
  Device d(true,false);d.station=d.ha=true;
  d.run(1500);assert(!d.rt.begin_remote_update()); // ordinary wake
  levels[5]=0;d.run(100);levels[5]=1;d.run(1500);
  assert(d.rt.begin_remote_update()&&!portal_service.update_power());
  assert(!d.rt.begin_remote_update());
  d.run(2000);assert(!d.sleeping);
  d.rt.end_remote_update();assert(portal_service.update_power());
  std::cout<<"PASS managed OTA requires awake session and excludes simultaneous local OTA.\n";
}
static void hardware_controls(){
  reset();configure_battery();save_wifi();assert(mark_ha_paired());
  const auto original=nvs;
  Device d(false,false);
  int applied=0,published=0;
  d.rt.io.apply_hardware=[&](){++applied;};
  d.rt.io.publish_settings=[&](){++published;};
  assert(hw.valid()&&hw[BRIGHTNESS]==25&&hw[SEGMENT_MA]==15&&hw[PAGE_SECONDS]==3);
  assert(hw[SLEEP_WATCH]==0&&hw[BLE_DURATION]==2000&&std::string(hw.choice(WIFI_PS))=="LIGHT");
  assert(!d.rt.edit_hardware(BRIGHTNESS,50));
  d.station=true;d.run(1000);
  assert(!d.rt.edit_hardware(BRIGHTNESS,50));
  d.ha=true;d.run(100);
  assert(!d.rt.remote_show()); // Short scheduled subscription, no live session.
  const auto writes=esphome::setting_writes;
  assert(!d.rt.edit_hardware(BRIGHTNESS,0)&&!d.rt.edit_hardware(BRIGHTNESS,101));
  assert(!d.rt.edit_hardware(BRIGHTNESS,12.5f)&&!d.rt.edit_hardware(TONE_HZ,NAN));
  assert(!d.rt.edit_hardware(SEGMENT_MA,9)&&!d.rt.edit_hardware(BLE_DURATION,5001));
  assert(!d.rt.edit_choice(WIFI_PS,"bad")&&!d.rt.edit_hardware(CONTROL_COUNT,0));
  assert(!portal_service.hardware(CONTROL_COUNT,0)&&!d.rt.edit_choice(CONTROL_COUNT,"HIGH"));
  esphome::save_fail=true;
  assert(!d.rt.edit_hardware(BRIGHTNESS,50));esphome::save_fail=false;
  assert(nvs==original&&applied==0&&hw[BRIGHTNESS]==25);
  const auto before=published;
  assert(d.rt.edit_hardware(BRIGHTNESS,50)&&d.rt.edit_choice(WIFI_PS,"HIGH"));
  assert(d.rt.edit_choice(SLEEP_WATCH,"Enabled")&&portal_service.hardware(BLE_DBM,-9));
  assert(applied==4&&published>=before+4&&esphome::setting_writes==writes+4);
  assert(d.rt.edit_hardware(BRIGHTNESS,50)&&esphome::setting_writes==writes+4);
  assert(d.rt.status().find("\"hardware\":"+hardware_json())!=std::string::npos);
  d.to_sleep(4000);
  assert(nvs.size()==original.size()+1&&nvs.count(0x564d4857UL));
  for(const auto &[key,value]:original)assert(nvs.at(key)==value);
  reset(false);hw={};
  Device wake(false,false);
  assert(hw[BRIGHTNESS]==50&&hw[SLEEP_WATCH]==1&&hw[BLE_DBM]==-9);
  assert(std::string(hw.choice(WIFI_PS))=="HIGH");
  // An invalid persisted value invalidates the record, without periodic rewrites.
  nvs[0x564d4857UL].assign(sizeof(HardwareSettings),0);
  const auto corrupt=nvs;load_hardware();
  assert(hw.valid()&&hw[BRIGHTNESS]==25&&hw[SLEEP_WATCH]==0&&hw[BLE_DBM]==3);
  assert(nvs==corrupt&&esphome::setting_writes==writes+4);
  std::cout<<"PASS hardware controls, limits, choice validation, failed save, isolated NVS, reload and invalid-record fallback.\n";
}
static void remote_display(){
  reset();configure_battery();save_wifi();assert(mark_ha_paired());activity.begin(fake_ms,false);
  Device d(false,false);
  std::vector<std::string> events;
  int diagnostics=0;
  d.rt.io.show_event=[&](const char *name){events.emplace_back(name);};
  d.rt.io.diagnostics=[&](){++diagnostics;};
  assert(!d.rt.remote_show()&&!d.rt.idle_online());
  levels[5]=0;d.run(100);levels[5]=1;d.run(1000);
  assert(events.empty()&&d.rt.radio_starting()&&!d.rt.remote_show());
  d.station=true;d.run(100);
  assert(events.empty()&&!d.rt.remote_show()&&d.rt.connection_ms()>0);
  d.ha=true;d.run(100);
  assert(d.rt.idle_online()&&diagnostics==1&&events==std::vector<std::string>{"single_press"});
  bool pending=true;
  d.rt.io.display_pending=[&](){return pending;};
  assert(!d.rt.remote_show());pending=false;
  const float good=d.voltage;
  d.voltage=10.39f;assert(!d.rt.remote_show());d.voltage=good;
  bool uploading=true;
  portal_service.upload_busy=[&](){return uploading;};
  assert(d.rt.busy()&&!d.rt.remote_show()&&!d.rt.edit_hardware(BRIGHTNESS,50));
  levels[5]=0;d.run(100);levels[5]=1;d.run(200);
  assert(events.size()==1);uploading=false;
  d.ha=false;d.run(300);assert(!d.rt.remote_show());
  d.ha=true;d.run(100);d.station=false;d.run(300);d.station=true;d.run(100);
  const auto stats=activity.snapshot(fake_ms);
  assert(stats.wifi_failures==1&&stats.ha_failures==1&&diagnostics==3&&events.size()==1);
  float displayed=NAN;
  d.rt.io.display=[&](float v){displayed=v;};
  d.supply=12.52f;
  const auto phase=voltmeter_schedule.next_ms;
  assert(d.rt.remote_show());
  d.run(500);assert(std::isnan(displayed)); // Fresh acquisition, never the cached 12.8 V.
  d.run(200);assert(displayed==d.supply&&diagnostics==4&&events.size()==1);
  assert(voltmeter_schedule.next_ms==phase);
  assert(portal_service.display_code(1111)&&!d.rt.remote_show());
  assert(d.shown=="1111");d.run(60100);
  assert(d.rt.begin_remote_update()&&!d.rt.remote_show()&&!d.rt.edit_hardware(BRIGHTNESS,50));
  d.rt.end_remote_update();
  std::cout<<"PASS remote SHOW fresh acquisition, session, subscription, voltage, busy, PIN and OTA guards, diagnostics and failure counts.\n";
}
static void deferred_gestures(){
  reset();configure_battery();save_wifi();assert(mark_ha_paired());
  Device d(false,false);std::vector<std::string> events;
  auto capture=[&](const char *s){events.emplace_back(s);};
  d.rt.io.show_event=capture;
  assert(!d.rt.ble_setup_allowed());
  levels[5]=0;d.run(100);levels[5]=1;d.run(1000);
  levels[5]=0;d.wait_for("CFG",11000);levels[5]=1;d.run(3200);
  assert(events.empty()&&d.rt.ble_setup_allowed()&&!d.rt.remote_show());
  const float good=d.voltage;
  d.voltage=NAN;assert(!d.rt.ble_setup_allowed());d.voltage=good;
  assert(d.rt.action("done")&&!d.rt.ble_setup_allowed());d.to_sleep();
  assert(events.empty());
  fake_ms=voltmeter_schedule.next_ms;
  Device wake(false,false);wake.rt.io.show_event=capture;
  wake.station=true;wake.run(1100);assert(events.empty());
  wake.ha=true;wake.run(1000);
  assert(events==std::vector<std::string>({"single_press","long_press"}));
  wake.to_sleep();
  fake_ms=voltmeter_schedule.next_ms;
  Device again(false,false);again.rt.io.show_event=capture;
  again.station=again.ha=true;again.to_sleep();assert(events.size()==2);
  reset();Device setup;setup.wait_for("CFG");setup.run(3800);
  assert(!setup.rt.ble_setup_allowed()); // Automatic provisioning lacks physical consent.
  std::cout<<"PASS physical CFG gate and delayed short/long SHOW events delivered once on a later subscribed wake.\n";
}
static void ble_windows(){
  for(auto duration:{1000,2500,5000}){
    reset();configure_battery();save_wifi();assert(mark_ha_paired());
    assert(save_radio_mode(RadioMode::BLE)&&change_hardware(BLE_DURATION,duration));
    const auto writes=esphome::setting_writes;
    Device d(false,false);Instant advertised=0;
    d.rt.io.publish_report=[&](uint32_t){assert(!advertised);advertised=fake_ms;};
    d.to_sleep();
    assert(advertised&&fake_ms==advertised+duration+200+10); // Final 10 ms simulator step.
    assert(!radio.enabled&&radio.enables==0&&esphome::setting_writes==writes);
  }
  std::cout<<"PASS BLE-only 1/2.5/5 s advertising deadlines plus 200 ms, no Wi-Fi or periodic NVS changes.\n";
}
static void buzzer_patterns(){
  UserSettings cfg;cfg.mode=12;cfg.audible=1;
  for(unsigned style:{1U,2U})for(bool critical:{false,true}){
    PolicyState state{};state.low=true;state.critical=critical;
    AlarmRuntime measurements{};measurements.last_voltage=critical?10.f:11.f;
    Schedule schedule{};Pattern pattern{};
    const unsigned period=critical?3000:5000;
    for(unsigned t=0;t<=period;++t){
      const auto phase=t%period;
      const bool expected=style==1?(phase<100||(critical&&phase>=200&&phase<300)):
          (phase<150||(critical&&((phase>=300&&phase<450)||(phase>=600&&phase<750))));
      assert(sound_tick(schedule,state,measurements,pattern,10000+t,cfg,style)==expected);
    }
    measurements.last_voltage=7.9f;
    assert(!sound_tick(schedule,state,measurements,pattern,10001+period,cfg,style)&&!pattern.active);
  }
  std::cout<<"PASS short and triple-critical buzzer patterns, warning/critical cadence and low-supply cutoff.\n";
}
int main() {
  charger_startup_display();charger_interrupt_display();
  charger_power_on();charger_setup();charger_show();charger_guards();charger_upload_gate();
  ota_boot_display(false);ota_boot_display(true);
  hardware_controls();remote_display();deferred_gestures();ble_windows();buzzer_patterns();
  scheduled_controls();firmware_window();beacon_test();radio_modes();managed_ota_gate();
  minute_reports(false);minute_reports(true);
  show_controls();charging_session(12);charging_session(24);show_to_charge();
  charge_controls(12);charge_controls(24);
  std::cout<<std::unitbuf;
  entire_window();
  for(auto command:{"wifi_saved","test","report"})pair_and_reboot(command);
  for(bool success:{false,true}){
    timed_report(false,false,true,success);
    timed_report(false,true,false,success);
    timed_report(true,true,true,success);
  }
  std::cout<<"PASS deep-sleep, cold battery-only and already paired reports retain short timeout and set marker on subscription only.\n";
  cold_saved_usb();pairing_wifi_loss();supply_during_pairing();cfg_timeout();paired_manual_test();mark_failure();late_save();wifi_fail();
}
