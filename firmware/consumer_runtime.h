#pragma once
#include "consumer_policy.h"
#include "activity.h"
#include "hardware_settings.h"
#include "settings_store.h"
#include "portal_service.h"
#include "configuration.h"
#include "awake_guard.h"
#include "button_policy.h"
#include "native_report.h"
#include "esphome/core/helpers.h"
#include "driver/usb_serial_jtag.h"
#include <functional>
#include <cstdio>
#ifndef VOLTMETER_GIT_REVISION
#define VOLTMETER_GIT_REVISION "development"
#endif
RTC_DATA_ATTR static voltmeter::AlarmRuntime voltmeter_alarm_runtime;
RTC_DATA_ATTR static uint64_t voltmeter_next_update_check{};
// At most one deferred gesture of each kind. No additional wake for delivery.
RTC_DATA_ATTR static uint8_t voltmeter_show_events{};
namespace voltmeter {
// IO adapters are bound to actual generated ESPHome components. All scheduling,
// confirmation, hysteresis and pulse timing use the same production policy as host tests.
struct ConsumerIO {
 std::function<float()> adc,voltage,temperature;
 std::function<void(bool)> isolate,beep,led,charging;
 std::function<void()> temperature_start,temperature_stop,display_off;
 std::function<bool()> temperature_pending,display_pending,station,subscribed,usb_connected,pending_boot,input_near_zero;
 std::function<void()> check_firmware,diagnostics,apply_hardware;
 std::function<void(const char *)> show_event;
 std::function<void(float)> display;
 std::function<void()> show_configuration;
 std::function<void(const std::string &)> show_status;
 std::function<void(float,bool,bool,bool,uint32_t)> publish;
 std::function<void(uint32_t)> publish_report;
 std::function<void(const std::string &)> publish_label;
 std::function<void()> sleep,publish_mode,publish_settings;
};
class ConsumerRuntime {
 public:
 ConsumerIO io;
 void begin() {
  load_settings();load_temperature_trim();load_charge_limits();load_radio_mode();load_hardware();const auto now=voltmeter_now_ms();
  initialize_schedule(voltmeter_schedule,voltmeter_battery_state,voltmeter_alarm_runtime,now,esp_reset_reason()==ESP_RST_DEEPSLEEP,settings);
  force_sample_=voltmeter_alarm_runtime.refresh_pending;
  if(esp_reset_reason()!=ESP_RST_DEEPSLEEP){voltmeter_next_update_check=0;voltmeter_show_events=0;}
  if(io.apply_hardware)io.apply_hardware();
  if(!operational_mode(settings.mode)||voltmeter_battery_state.nominal!=settings.mode){
   voltmeter_battery_state={};voltmeter_schedule.confirmation_ms=voltmeter_schedule.monitor_ms=voltmeter_schedule.beep_ms=0;
   voltmeter_alarm_runtime.exceptional=false;voltmeter_alarm_runtime.valid=false;voltmeter_alarm_runtime.last_voltage=NAN;
   voltmeter_alarm_runtime.refresh_pending=false;voltmeter_alarm_runtime.invalid_retries=0;voltmeter_alarm_runtime.mismatch_samples=0;voltmeter_alarm_runtime.mismatch_since=0;
   voltmeter_alarm_runtime.consistency=operational_mode(settings.mode)?ModeConsistency::UNAVAILABLE:ModeConsistency::UNCONFIGURED;
   force_sample_=true;
  }
  portal_service.updated=[this](){
   // Keep the new version visible, without authorizing another upload.
   start_session(voltmeter_now_ms());code_used_=true;
  };
  portal_service.update_power=[this](){
   return io.station()&&supply_allows_transmit(io.voltage())&&!portal_&&!pairing_&&!remote_update_;
  };
  portal_service.display_code=[this](unsigned pin){
   const auto at=voltmeter_now_ms();
   if(code_used_ || manual_end_<at+190000 || !portal_service.update_power() || io.display_pending())return false;
   code_used_=true;
   show(std::to_string(pin));result_until_=at+60000;
   return true;
  };
  portal_service.hardware=[this](unsigned key,float value){
   if(busy()||!change_hardware(key,value))return false;
   if(io.apply_hardware)io.apply_hardware();
   if(io.publish_settings)io.publish_settings();
   return true;
  };
  portal_service.trim=[this](float value){return set_temperature(value);};
  portal_service.status=[this](){return this->status();};
  portal_service.save=[this](const UserSettings &candidate){
   auto before=settings;if(!save_settings(candidate))return false;
   const bool mode_changed=before.mode!=settings.mode;
   if(mode_changed)charging_=false;  // A new profile must cross its own start threshold.
   const bool thresholds_changed=before.warning12!=settings.warning12||before.critical12!=settings.critical12||before.warning24!=settings.warning24||before.critical24!=settings.critical24;
   apply_settings(voltmeter_schedule,voltmeter_battery_state,voltmeter_alarm_runtime,before,settings,voltmeter_now_ms());
   if(mode_changed||thresholds_changed){
    // Cancel partial acquisition: none of its pre-save values may qualify the new profile.
    sample_phase_=0;first_=second_=NAN;io.isolate(true);io.temperature_stop();fresh_ready_=false;force_sample_=true;
   }
   if(mode_changed||!settings.audible){pattern_={};io.beep(false);}
   if(io.publish_mode)io.publish_mode();
   if(io.publish_settings)io.publish_settings();
   io.publish_label(settings.name);feedback_=settings.mode?"Settings saved":"Settings saved; select12V or24V to enable battery monitoring";return true;
  };
  portal_service.radio=[this](const std::string &name){return set_radio(name);};
  portal_service.action=[this](const std::string &a){return this->action(a);};
  io.publish_label(settings.name);
  if(io.publish_settings)io.publish_settings();
  if(io.publish_mode)io.publish_mode();
  const auto wake=esp_sleep_get_wakeup_cause();
  const bool gpio=wake==ESP_SLEEP_WAKEUP_GPIO||wake==ESP_SLEEP_WAKEUP_EXT0||wake==ESP_SLEEP_WAKEUP_EXT1;
  const bool held=gpio_get_level(GPIO_NUM_5)==0;
  ignore_held_=voltmeter_schedule.wait_release;
  if(!ignore_held_&&accept_manual(voltmeter_schedule,now,gpio||held,true)) {press_={millis(),0,false};button_pending_=true;}
  const bool saved=voltmeter_has_saved_wifi();
  paired_=ha_paired();
  initial_setup_=wifi_enabled()&&!saved&&!voltmeter_initial_portal_attempted;
  cold_=esp_reset_reason()!=ESP_RST_DEEPSLEEP;
  // An upgrade can retain Wi-Fi even though HA was never set up. Check USB
  // again after the first sample, once the computer has enumerated the board.
  usb_setup_pending_=wifi_enabled()&&cold_&&saved&&!paired_&&!button_pending_;
  if(cold_)show("InIt");
  if(io.pending_boot&&io.pending_boot()&&saved){show_requested_=true;force_sample_=true;}
  // Only a new power-on can start unattended bench configuration. Timer
  // wakes, fault resets and the post-OTA verification path do not qualify.
  bench_boot_=esp_reset_reason()==ESP_RST_POWERON&&wifi_enabled()&&!button_pending_&&!show_requested_;
  initialized_=true;
 }
 void tick() {
  if(!initialized_||remote_update_)return;
  const auto now=voltmeter_now_ms();
  io.beep(sound_tick(voltmeter_schedule,voltmeter_battery_state,voltmeter_alarm_runtime,pattern_,now,settings,hw[PULSE_STYLE])||now<test_until_);
  button_tick(now);
  if(portal_&&now>=portal_end_){
   // A save already accepted by the HTTP handler can still be sampling.
   if(!paired_&&(portal_network_||wifi_saved_queued_)){
    if(!network_&&portal_service.close)portal_service.close();
    portal_=portal_sample_=false;portal_start_at_=0;
   }else {close_portal();return;}
  }
  if((network_==2||session_end_)&&sample_phase_)network_tick(now);
  if(sample_phase_) {sample_tick(now);return;}
  network_tick(now);
  if(session_end_){
   // SHOW and charging use one live timer. Advance the regular schedule
   // without triggering a second sample, keeping its phase for sleep.
   if(due(voltmeter_schedule,now))consume_report(voltmeter_schedule,now);
   if(now>=next_live_){
    advance(next_live_,now,LIVE_SAMPLE_MS);
    force_sample_=true;
   }
  }
  if(wifi_saved_queued_&&!network_){wifi_saved_queued_=false;portal_network_=true;fresh_report_=true;}
  if(!network_&&!portal_&&!result_until_&&due(voltmeter_schedule,now)&&!scheduled_pending_){consume_report(voltmeter_schedule,now);scheduled_pending_=true;fresh_report_=true;}
  if(pairing_&&network_==2&&now>=portal_status_sample_){
   portal_sample_=true;portal_status_sample_=now+30000;
  }
  const bool urgent=force_sample_||(pairing_&&portal_sample_)||(voltmeter_schedule.confirmation_ms&&voltmeter_schedule.confirmation_ms<=now)||(voltmeter_schedule.monitor_ms&&voltmeter_schedule.monitor_ms<=now);
  if((!fresh_ready_||urgent)&&(!network_||(urgent&&network_!=4))&&(measurement_due(voltmeter_schedule,now)||fresh_report_||manual_display_||portal_sample_||force_sample_)) {
   start_sample(now);return;
  }
  if(initial_setup_&&!sample_phase_&&!network_) {initial_setup_=false;open_portal(now);return;}
  if(fresh_ready_&&!network_) {
   fresh_ready_=false;
   if(usb_setup_pending_){
    usb_setup_pending_=false;
    if(!button_pending_&&!manual_display_&&!portal_&&io.usb_connected())portal_network_=true;
   }
   if(bench_boot_){
    bench_boot_=false;
    if(near_zero_&&!button_pending_&&!show_requested_&&!portal_&&!portal_network_&&voltmeter_has_saved_wifi()){
     usb_frame_at_=now+USB_FRAME_MS;
     bench_request_=show_requested_=true;
    }
   }
   if(manual_display_){if(near_zero_||io.usb_connected()||(std::isfinite(io.voltage())&&io.voltage()>=LOCAL_SOUND_MIN_V))io.display(io.voltage());manual_display_=false;}
   if(io.display_pending()){fresh_ready_=true;return;}
   const bool exceptional=voltmeter_alarm_runtime.exceptional;
   const bool requested=show_requested_;
   const bool bench=requested&&bench_request_&&near_zero_;
   bench_request_=show_requested_=false;
   if(((!portal_&&(requested||(wifi_enabled()&&(charging_||scheduled_pending_||exceptional))))||portal_network_)&&(network_power()||bench)&&voltmeter_has_saved_wifi()) {
    voltmeter_alarm_runtime.exceptional=false;start_network(now,requested,bench);return;
   }
   if(!portal_&&!wifi_enabled()&&ble_enabled()&&(requested||scheduled_pending_||exceptional)&&supply_allows_transmit(io.voltage())){
    publish_transports(now);
    voltmeter_alarm_runtime.exceptional=false;
   }
   if(scheduled_pending_||exceptional||portal_network_){feedback_=supply_allows_transmit(io.voltage())?"No saved Wi-Fi":"Radio skipped: invalid voltage or below10.4V";}
   scheduled_pending_=fresh_report_=portal_network_=false; // Retain a Critical report pending until a permitted attempt.
  }
  if(result_until_){
   if(now<result_until_)return;
   result_until_=0;
   if(portal_&&!network_){io.show_configuration();start_portal_radio();}
   else if(!io.display_pending())io.display_off();
  }
  if(portal_) {
   // Keep status fresh without radio tests on every sample; no timer extension.
   if(now>=portal_status_sample_){portal_sample_=true;portal_status_sample_=now+30000;}
   return;
  }
  if(now<ble_report_end_||button_pending_||io.display_pending()||pattern_.active||now<test_until_||network_||fresh_ready_||fresh_report_)return;
  io.beep(false);io.temperature_stop();io.display_off();io.sleep();
 }
 bool action(const std::string &a) {
  if(!portal_)return false;
  if(a=="defaults"){
   if(busy()||!save_hardware(HardwareSettings{}))return false;
   if(io.apply_hardware)io.apply_hardware();
   return save_charge_limits(ChargeLimits{})&&set_radio("Both")&&portal_service.save(UserSettings{});
  }
  if(a=="done"){close_requested_=true;return true;}
  if(a=="buzzer"){test_until_=voltmeter_now_ms()+150;return true;}
  if(a=="wifi_saved"){wifi_saved_queued_=true;feedback_="Wi-Fi saved; connection test queued";return true;}
  if(a=="test"||a=="report") {
   if(network_||portal_network_||sample_phase_)return false;
   portal_network_=true;fresh_report_=true;feedback_=paired_?"Starting a short connection test":"Connecting to Wi-Fi for up to 15 minutes of Home Assistant setup";return true;
  }
  return false;
 }
 std::string status() const {
  auto number=[](float v){if(!std::isfinite(v))return std::string("null");char s[32];std::snprintf(s,sizeof(s),"%.3f",v);return std::string(s);};
  const auto &s=settings;
  return "{\"device_name\":"+json_string(s.name)+",\"mode\":"+json_string(mode_name(s.mode))+",\"mode_value\":"+std::to_string(s.mode)+",\"mode_mismatch\":"+json_string(consistency_name(voltmeter_alarm_runtime.consistency))+",\"voltage\":"+number(io.voltage())+
   ",\"temperature\":"+number(io.temperature())+",\"alarm\":"+json_string(alarm_name(alarm(voltmeter_battery_state)))+
   ",\"valid\":"+(voltmeter_alarm_runtime.valid?"true":"false")+",\"warning12\":"+number(s.warning12/1000.f)+",\"critical12\":"+number(s.critical12/1000.f)+
   ",\"warning24\":"+number(s.warning24/1000.f)+",\"critical24\":"+number(s.critical24/1000.f)+",\"report_minutes\":"+std::to_string(s.report_minutes)+
   ",\"audible\":"+(s.audible?"true":"false")+",\"radio_mode\":"+json_string(radio_mode_name())+",\"revision\":"+json_string(VOLTMETER_GIT_REVISION)+",\"identifier\":"+json_string(esphome::get_mac_address())+
   ",\"wifi_connected\":"+(io.station()?"true":"false")+",\"ha_connected\":"+(io.subscribed()?"true":"false")+",\"ha_paired\":"+(paired_?"true":"false")+",\"feedback\":"+json_string(feedback_)+
   ",\"hardware\":"+hardware_json()+",\"history\":"+activity.history_json(voltmeter_now_ms())+"}";
 }
 bool busy() const {
  return remote_update_||(portal_service.upload_busy&&portal_service.upload_busy());
 }
 bool ble_setup_allowed() const {
  return physical_cfg_&&portal_&&!portal_start_at_&&!network_&&!portal_network_&&!wifi_saved_queued_&&!close_requested_&&
         !result_until_&&!busy()&&voltmeter_now_ms()<portal_end_&&supply_allows_transmit(io.voltage());
 }
 bool edit_hardware(Control key,float value){
  if(editable()&&portal_service.hardware(key,value)){hold_edit_reply();return true;}
  if(io.publish_settings)io.publish_settings();
  return false;
 }
 bool edit_choice(Control key,const std::string &value){
  if(key>=CONTROL_COUNT)return false;
  for(unsigned i=0;i<3 && controls[key].choices[i];++i)
   if(value==controls[key].choices[i])return edit_hardware(key,i);
  if(io.publish_settings)io.publish_settings();
  return false;
 }
 bool remote_show(){
  if(!editable()||network_!=3||!session_end_||portal_||pairing_||busy()||result_until_||
     io.display_pending()||!network_power())return false;
  usb_frame_at_=0;
  manual_display_=true;
  if(!sample_phase_)force_sample_=true;
  return true;
 }
 bool radio_starting() const {return network_==1||network_==2;}
 bool idle_online() const {return network_==3&&session_end_&&!sample_phase_&&!button_pending_&&
                                  !busy()&&!portal_&&!pairing_&&!result_until_;}
 float connection_ms() const {return connect_ms_;}
 // All native controls use the portal validator and its alarm reset semantics.
 bool edit_settings(const UserSettings &candidate) {
  if(editable()&&portal_service.save(candidate)){hold_edit_reply();return true;}
  if(io.publish_settings)io.publish_settings();
  return false;
 }
 bool edit_threshold(uint16_t LegacyUserSettings::*field,float volts) {
  if(!std::isfinite(volts)||volts<8||volts>36){
   if(io.publish_settings)io.publish_settings();
   return false;
  }
  auto candidate=settings;
  candidate.*field=std::lround(volts*100)*10;
  return edit_settings(candidate);
 }
 bool edit_charge_limit(uint16_t ChargeLimits::*field,float volts) {
  bool saved=false;
  if(editable() && std::isfinite(volts) && volts>=10.4f && volts<=36.f){
   auto next=charge_limits;
   next.*field=std::lround(volts*100)*10;
   const bool changed=next.*field!=charge_limits.*field;
   const int profile=(field==&ChargeLimits::start12 || field==&ChargeLimits::stop12)?12:24;
   saved=save_charge_limits(next);
   // An acquisition already in progress will use the new limits on completion.
   if(saved && changed && profile==settings.mode && !sample_phase_)force_sample_=true;
  }
  if(io.publish_settings)io.publish_settings();
  if(saved)hold_edit_reply();
  return saved;
 }
 bool edit_temperature(float offset) {
  if(editable()){const bool saved=set_temperature(offset);if(saved)hold_edit_reply();return saved;}
  if(io.publish_settings)io.publish_settings();
  return false;
 }
 bool set_temperature(float offset) {
  const auto old=temperature_tenths;
  const bool saved=save_temperature_trim(offset);
  if(saved&&old!=temperature_tenths)force_sample_=true;
  if(io.publish_settings)io.publish_settings();
  return saved;
 }
 bool set_radio(const std::string &name){
  RadioMode mode;const bool saved=parse_radio_mode(name,mode)&&save_radio_mode(mode);
  if(io.publish_settings)io.publish_settings();
  if(saved&&session_end_)renew_session(voltmeter_now_ms());
  return saved;
 }
 bool edit_radio(const std::string &name){
  if(editable()){const bool saved=set_radio(name);if(saved)hold_edit_reply();return saved;}
  if(io.publish_settings)io.publish_settings();
  return false;
 }
 // Native HA update entity calls this before starting the HTTP OTA.
 bool begin_remote_update(){
  if(remote_update_||!editable()||network_!=3||!session_end_||!io.station()||
     !supply_allows_transmit(io.voltage())||voltmeter_battery_state.critical||
     portal_||pairing_||(portal_service.upload_busy&&portal_service.upload_busy()))return false;
  io.beep(false);remote_update_=true;
  voltmeter_extend_guard(180000000ULL);
  return true;
 }
 void end_remote_update(){
  if(!remote_update_)return;
  remote_update_=false;
  start_session(voltmeter_now_ms());
 }
 bool remote_check_allowed() const {
  return !remote_update_&&network_==3&&io.station()&&io.subscribed()&&
         !portal_&&!pairing_&&supply_allows_transmit(io.voltage())&&
         !(portal_service.upload_busy&&portal_service.upload_busy());
 }
 void check_firmware(uint64_t now){
  if(!io.check_firmware||!remote_check_allowed())return;
  if((session_end_&&!session_checked_)||now>=voltmeter_next_update_check){
   session_checked_=true;
   voltmeter_next_update_check=now+21600000ULL;
   update_check_end_=now+15000;
   if(!session_end_)voltmeter_extend_guard(25000000ULL);
   io.check_firmware();
  }
 }
 void request_buzzer_test(){test_until_=voltmeter_now_ms()+150;}
 protected:
 bool initialized_{},force_sample_{},ignore_held_{},button_pending_{},button_latched_{},manual_display_{},initial_setup_{};
 bool portal_{},close_requested_{},portal_sample_{},portal_network_{},scheduled_pending_{},fresh_report_{},fresh_ready_{};
 uint8_t sample_mode_{};
 unsigned sample_phase_{},network_{};float first_{NAN},second_{NAN};
 uint64_t sample_at_{},portal_end_{},portal_status_sample_{},network_at_{},test_until_{};
 std::string feedback_{"Ready"};Pattern pattern_{};ButtonPress press_{};
 static constexpr uint64_t FIRST_HA_MS=15ULL*60*1000, NORMAL_HA_MS=6000, REPORT_CONTROL_MS=2000;
 bool paired_{},pairing_{},cold_{},usb_setup_pending_{},show_network_{};
 bool near_zero_{},bench_boot_{},bench_request_{},bench_session_{},bench_cfg_{};
 bool setup_power() const {
  return supply_allows_transmit(io.voltage())||io.usb_connected()||(bench_cfg_&&near_zero_);
 }
 bool network_power() const {
  return supply_allows_transmit(io.voltage())||(portal_network_&&setup_power())||(bench_session_&&near_zero_);
 }
 static constexpr uint64_t SHOW_MS=600000, LIVE_SAMPLE_MS=60000;
 bool show_requested_{},charging_{},code_used_{};
 uint64_t manual_end_{},ble_report_end_{},update_check_end_{};
 bool remote_update_{},session_checked_{};
 // Only fresh, plausible readings can renew the charging watchdog.
 void update_charging(float volts,uint64_t now){
  const bool is24=sample_mode_==24;
  const float start=(is24?charge_limits.start24:charge_limits.start12)/1000.f;
  const float stop=(is24?charge_limits.stop24:charge_limits.stop12)/1000.f;
  charging_=operational_mode(sample_mode_)&&std::isfinite(volts)&&volts<=(is24?36.f:18.f)&&
            (charging_?volts>stop:volts>=start);
  if(io.charging)io.charging(charging_);
  if(session_end_)renew_session(now);
 }
 void renew_session(uint64_t now){
  session_end_=std::max<uint64_t>(manual_end_,now+(charging_&&wifi_enabled()?90000:1000));
  voltmeter_extend_guard((session_end_-now+30000ULL)*1000ULL);
 }
 uint64_t session_end_{},next_live_{};
 bool editable() const {
  if(!io.station()||!io.subscribed()||network_<1||network_>3)return false;
  if(session_end_)return network_==3&&voltmeter_now_ms()<session_end_;
  // HA can react to the first published states before network_tick marks the
  // subscription complete. Only already-paired reports may accept this path.
  return paired_&&!portal_&&!pairing_;
 }
 void hold_edit_reply() {
  // Flush accepted, persisted settings to HA before disconnecting. Do not start
  // a SHOW session or extend the independent awake guard.
  if(!session_end_&&network_==3)network_at_=voltmeter_now_ms();
 }
 void start_session(uint64_t now,bool manual=true){
  show_requested_=false;
  if(manual){session_checked_=false;manual_end_=now+SHOW_MS;code_used_=false;}
  next_live_=now+LIVE_SAMPLE_MS;
  renew_session(now);
 }
 uint64_t result_until_{};
 // Only automatic USB startup shows connection progress during a live session.
 // Pace the display independently of Wi-Fi, API subscription and the awake guard.
 static constexpr uint64_t USB_FRAME_MS=500;
 uint64_t usb_frame_at_{};
 bool usb_ha_shown_{};
 unsigned shown_minutes_{};
 void show(const std::string &text){if(io.show_status)io.show_status(text);}
 void show_result(const char *text,uint64_t now){
  if(!show_network_&&!usb_frame_at_)return;
  usb_frame_at_=0;
  show(text);result_until_=now+3000;
 }
 void usb_progress(uint64_t now,bool connected){
  if(!usb_frame_at_||network_==1||now<usb_frame_at_)return;
  if(!io.station())show_result("Err1",now);
  else if(!usb_ha_shown_){
   show("HA");usb_ha_shown_=true;usb_frame_at_=now+USB_FRAME_MS;
  }else if(network_==3&&connected)show_result(paired_?"donE":"Err3",now);
  else if(!connected&&now-network_at_>=NORMAL_HA_MS)show_result("Err2",now);
 }
 void show_remaining(uint64_t elapsed){
  if(elapsed>=FIRST_HA_MS)return;
  const unsigned minutes=static_cast<unsigned>((FIRST_HA_MS-elapsed+59999)/60000);
  if(minutes==shown_minutes_)return;
  shown_minutes_=minutes;
  show(std::string("HA")+(minutes<10?"0":"")+std::to_string(minutes));
 }
 void button_tick(uint64_t now) {
  const bool held=gpio_get_level(GPIO_NUM_5)==0;
  if(ignore_held_){if(!held)ignore_held_=false;return;}
  if(!held&&!button_pending_)button_latched_=false;
  if(held&&!button_pending_&&!button_latched_){press_={millis(),0,false};button_pending_=true;if(!portal_&&!pairing_&&!session_end_)voltmeter_manual_guard();}
  if(!button_pending_)return;
  auto kind=classify_press(press_,millis(),held);if(kind==Press::WAIT)return;
  button_pending_=false;button_latched_=true;
  if(busy())return;  // A SHOW gesture must not overwrite an active OTA PIN.
  voltmeter_show_events|=kind==Press::CONFIGURE?2:1;
  flush_events();
  if(kind==Press::CONFIGURE){physical_cfg_=true;if(!portal_)open_portal(now);}
  else if(!portal_&&!pairing_){
   usb_frame_at_=result_until_=0;
   manual_display_=true;
   if(!sample_phase_)force_sample_=true;
   if(network_>=1&&network_<=3)start_session(now);
   else bench_request_=show_requested_=true;
  }
 }
 void open_portal(uint64_t now) {
  bench_cfg_=physical_cfg_||bench_boot_;
  bench_boot_=bench_request_=show_requested_=false;
  if(network_)stop_network(false);
  pairing_=usb_setup_pending_=show_network_=false;result_until_=0;
  portal_network_=wifi_saved_queued_=manual_display_=false;
  portal_=true;portal_end_=now+300000;portal_status_sample_=now+30000;portal_sample_=true;
  voltmeter_initial_portal_attempted=true;voltmeter_configuration_guard();
  io.show_configuration(); // A low-current, latched frame until the radio changes role.
  portal_start_at_=now+2200;
 }
 uint64_t portal_start_at_{};
 void start_portal_radio() {
  if(!setup_power()){feedback_="Configuration radio unavailable at this supply voltage; use USB";close_portal();return;}
  auto *wifi=esphome::wifi::global_wifi_component;
  auto ap=wifi->get_ap();auto mac=esphome::get_mac_address();ap.set_ssid("Voltmeter-"+mac.substr(mac.size()-6));wifi->set_ap(ap);
  voltmeter_begin_configuration();
  if(portal_service.resume&&!portal_service.resume()){
   feedback_="Could not restart the configuration hotspot";
   close_portal();show("Err1");result_until_=voltmeter_now_ms()+3000;
  }
 }
 void close_portal() {
  bench_cfg_=false;
  result_until_=0;pairing_=show_network_=false;
  physical_cfg_=false;portal_=false;close_requested_=false;portal_start_at_=0;portal_sample_=fresh_report_=manual_display_=initial_setup_=wifi_saved_queued_=false;force_sample_=voltmeter_alarm_runtime.refresh_pending;sample_phase_=0;
  if(portal_service.close)portal_service.close();
  io.isolate(true);stop_network(false);io.display_off();io.temperature_stop();io.beep(false);
 }
 void start_sample(uint64_t now) {
  sample_mode_=settings.mode;force_sample_=false;
  io.temperature_start(); // One-shot always precedes any newly requested radio activity.
  io.isolate(false);sample_phase_=1;sample_at_=now+100;
  fresh_report_=false;portal_sample_=false;
 }
 void sample_tick(uint64_t now) {
  if(now<sample_at_)return;
  if(sample_phase_==1){first_=io.adc();sample_phase_=2;sample_at_=now+250;return;}
  if(sample_phase_==2){second_=io.adc();sample_phase_=3;sample_at_=now+250;return;}
  float v=median_voltage(first_,second_,io.adc());io.isolate(true);io.temperature_stop();sample_phase_=0;
  // Use the entire untrimmed window, never NaN alone. A missing input is
  // unavailable even if a stored calibration would lift it into range.
  near_zero_=io.input_near_zero&&io.input_near_zero();
  if(near_zero_)v=NAN;
  else bench_session_=bench_cfg_=false;  // A later loss of input is not a new setup request.
  auto result=measured(voltmeter_schedule,voltmeter_battery_state,voltmeter_alarm_runtime,now,v,sample_mode_,settings);
  voltmeter_alarm_runtime.refresh_pending=false;
  io.publish(v,result.valid,result.low,result.critical,voltmeter_alarm_runtime.sequence);if(io.publish_mode)io.publish_mode();fresh_ready_=true;
  activity.sample(now,result.valid?v:NAN,io.temperature());
  update_charging(v,now);
  if(session_end_){
   if(manual_display_){
    if(near_zero_||io.usb_connected()||(std::isfinite(v)&&v>=LOCAL_SOUND_MIN_V))io.display(v);
    manual_display_=false;
   }
   // The BLE copy is useful even during a temporary HA outage.
   if(supply_allows_transmit(v))publish_transports(now);
   if(network_==3&&io.subscribed()&&io.diagnostics)io.diagnostics();
   if(network_==3&&io.subscribed())voltmeter_alarm_runtime.exceptional=false;
   fresh_ready_=false;
  }
  if(portal_&&!portal_start_at_&&!network_&&!setup_power()){close_portal();return;}
  if(network_&&network_!=4&&!network_power()){feedback_="Radio stopped: supply below10.4V or invalid measurement";io.display_off();result_until_=0;stop_network(true);}
 }
 void start_network(uint64_t now,bool requested,bool bench) {
  auto *wifi=esphome::wifi::global_wifi_component;
  esphome::wifi::SavedWifiSettings saved{};
  auto pref=esphome::global_preferences->make_preference<esphome::wifi::SavedWifiSettings>(88491487UL,true);
  if(!pref.load(&saved)||!std::memchr(saved.password,0,sizeof(saved.password))){feedback_="Saved Wi-Fi invalid";scheduled_pending_=portal_network_=false;return;}
  // Stop setup HTTP and DNS before switching to the restricted LAN routes.
  if(portal_&&portal_service.close)portal_service.close();
  portal_start_at_=0;
  pairing_=portal_network_&&!paired_;
  show_network_=!requested&&(portal_network_||cold_);
  if(requested||(charging_&&wifi_enabled()&&!portal_network_))start_session(now,requested);
  bench_session_=bench;
  if(bench)code_used_=true;  // Require a new SHOW before an OTA PIN if a battery is added.
  result_until_=0;shown_minutes_=0;
  if(pairing_){
   // A Wi-Fi save in the last second of CFG must still get a full attempt.
   const auto remaining=portal_&&portal_end_>now?portal_end_-now:0;
   voltmeter_extend_guard(remaining>30000?(remaining+10000)*1000ULL:40000000ULL);
  }
  if(show_network_||usb_frame_at_)show("Conn");
  else if(cold_&&requested)io.display_off();  // A silent OTA session has no status frame to replace InIt.
  wifi->disable();wifi->set_ap_timeout(0);
  wifi->clear_sta();wifi->enable(); // Framework loads key88491487 before any RAM STA override.
  fresh_report_=false;
  network_=1;network_at_=now;feedback_="Connecting to Wi-Fi";
  connect_ms_=NAN;session_failure_counted_=false;
  publish_transports(now);
 }
 bool restore_after_disconnect_{},wifi_saved_queued_{};
 void stop_network(bool restore) {
  usb_frame_at_=0;
  if(portal_service.lan)portal_service.lan(false);
  manual_end_=session_end_=0;led_on_=bench_session_=false;
  voltmeter_request_api_disconnect();network_=4;network_at_=voltmeter_now_ms();restore_after_disconnect_=restore;io.led(false);
 }
 void finish_disconnect() {
  esphome::wifi::global_wifi_component->disable();network_=0;io.led(false);
  scheduled_pending_=portal_network_=pairing_=show_network_=false;
  if(restore_after_disconnect_&&portal_){
   if(voltmeter_now_ms()>=portal_end_){close_portal();return;}
   if(!result_until_){io.show_configuration();start_portal_radio();}
  }
 }
 void network_tick(uint64_t now) {
  if(close_requested_){close_portal();return;}
  if(portal_&&portal_start_at_&&now>=portal_start_at_){portal_start_at_=0;start_portal_radio();}
  if(!network_)return;
  if(network_==4){if(now-network_at_>=250)finish_disconnect();return;}
  if(session_end_&&now>=session_end_){stop_network(false);return;}
  if(portal_service.lan)portal_service.lan(io.station());
  const bool connected=io.station()&&io.subscribed();
  usb_progress(now,connected);
  if(connected!=led_on_){led_on_=connected;io.led(connected);}
  if(connected){flush_events();session_failure_counted_=false;}
  if(session_end_&&network_>=2){
   // Allow the station and HA to reconnect without extending the deadline.
   if(!connected){
    if(!session_failure_counted_&&(network_==3||now-network_at_>=NORMAL_HA_MS)){
     if(io.station())activity.ha_failure();else activity.wifi_failure();
     session_failure_counted_=true;
    }
    network_=2;return;
   }
   if(network_==3){check_firmware(now);return;}
  }
  if(network_==1){
   if(io.station()){
    connect_ms_=float(now-network_at_);network_=2;network_at_=now;feedback_="Wi-Fi connected; waiting for Home Assistant state subscription";
    if(pairing_){
     // Pairing is a separate station-only phase. The AP's five-minute clock
     // must neither expose the setup server longer nor cut this wait short.
     portal_=false;portal_sample_=wifi_saved_queued_=false;
     portal_status_sample_=now+30000;
     voltmeter_extend_guard((FIRST_HA_MS+10000ULL)*1000ULL);
     show_remaining(0);
    }else if(show_network_)show("HA");
   }
   else if(now-network_at_>=12000){activity.wifi_failure();feedback_="Wi-Fi failed (12 second timeout); Home Assistant not reached";show_result("Err1",now);stop_network(true);}
  }else if(network_==2){
   if(!io.station()){activity.wifi_failure();feedback_="Wi-Fi disconnected; Home Assistant not reached";show_result("Err1",now);stop_network(true);}
   else if(io.subscribed()){
    network_=3;network_at_=now;
    if(io.diagnostics)io.diagnostics();
    if(session_end_)voltmeter_alarm_runtime.exceptional=false;
    if(!paired_)paired_=mark_ha_paired();
    feedback_=paired_?"Wi-Fi and Home Assistant subscription succeeded; states queued":"HA subscribed but pairing marker could not be saved";
    if(!usb_frame_at_)show_result(paired_?"donE":"Err3",now);
    check_firmware(now);
   }
   else if(now-network_at_>=(pairing_?FIRST_HA_MS:NORMAL_HA_MS)){
    activity.ha_failure();feedback_=pairing_?"Home Assistant subscription timed out (15 minutes)":"Wi-Fi succeeded; Home Assistant subscription timed out (6 seconds)";
    show_result("Err2",now);stop_network(true);
   }else if(pairing_)show_remaining(now-network_at_);
  }else if(now>=update_check_end_&&now-network_at_>=((pairing_||portal_)?1000:REPORT_CONTROL_MS)){stop_network(true);}
 }
 bool led_on_{},physical_cfg_{},session_failure_counted_{};
 float connect_ms_{NAN};
 void publish_transports(uint64_t now){
  io.publish_report(++voltmeter_report_sequence);
  if(ble_enabled()&&supply_allows_transmit(io.voltage()))ble_report_end_=now+hw[BLE_DURATION]+200;
 }
 void flush_events(){
  if(!io.show_event||!io.subscribed()||!io.station())return;
  if(voltmeter_show_events&1)io.show_event("single_press");
  if(voltmeter_show_events&2)io.show_event("long_press");
  voltmeter_show_events=0;
 }
};
inline ConsumerRuntime consumer;
}
