#pragma once
#include "consumer_runtime.h"
#include "esp_pm.h"
#include "esp_wifi.h"
#include "esp_system.h"

namespace voltmeter {
// Only the application loop owns the board controls. No extra polling tasks.
inline bool going_to_sleep{}, subscribed_led{}, sounding{};
inline int active_cpu_policy{-1};
inline bool cpu_policy_failed{};
inline void apply_cpu_policy(bool idle) {
  // Permit automatic light sleep only between operations on a live station.
  // Never infer that light sleep occurred from this configuration.
  const int requested=consumer.busy()?0:hw[CPU_MODE];
  const int policy=requested==2&&!idle?1:requested;
  if(policy==active_cpu_policy)return;
  esp_pm_config_t cfg{};
  cfg.max_freq_mhz=80;
  cfg.min_freq_mhz=policy?40:80;
  cfg.light_sleep_enable=policy==2;
  cpu_policy_failed=esp_pm_configure(&cfg)!=ESP_OK;
  active_cpu_policy=policy;
}
inline const char *cpu_status() {
  if(cpu_policy_failed||active_cpu_policy<0)return "Unknown";
  return controls[CPU_MODE].choices[active_cpu_policy];
}
inline float status_duty(uint64_t ms) {
  if(!hw[LED_STYLE]||!hw[LED_PCT])return 0;
  bool lit=subscribed_led;
  if(hw[LED_STYLE]==2){
    if(consumer.busy())lit=ms%400<200;
    else if(consumer.radio_starting())lit=ms%1500<100;
  }
  return lit?hw[LED_PCT]/100.f:0.f;
}
inline void configure_wifi(){
  auto *wifi=esphome::wifi::global_wifi_component;
  wifi->set_power_save_mode(static_cast<esphome::wifi::WiFiPowerSaveMode>(hw[WIFI_PS]));
  wifi->set_output_power(float(hw[WIFI_DBM]));
  // The setters persist in the framework for future reconnects. Apply to a
  // running station as well. Diagnostics read back the driver's accepted values.
  if(wifi->is_connected()){
    wifi_ps_type_t ps[]={WIFI_PS_NONE,WIFI_PS_MIN_MODEM,WIFI_PS_MAX_MODEM};
    esp_wifi_set_ps(ps[hw[WIFI_PS]]);
    esp_wifi_set_max_tx_power(int8_t(hw[WIFI_DBM]*4));
  }
}
struct StationInfo {
  float rssi{NAN}, channel{NAN}, tx{NAN};
  const char *power_save{"Unknown"};
  char bssid[18]{"Unknown"},ip[64]{"Unknown"};
  StationInfo(){
    wifi_ap_record_t ap{};
    if(esp_wifi_sta_get_ap_info(&ap)==ESP_OK){
      rssi=ap.rssi;channel=ap.primary;
      std::snprintf(bssid,sizeof(bssid),"%02X:%02X:%02X:%02X:%02X:%02X",
                    ap.bssid[0],ap.bssid[1],ap.bssid[2],ap.bssid[3],ap.bssid[4],ap.bssid[5]);
      esphome::wifi::global_wifi_component->get_ip_addresses()[0].str_to(ip);
    }
    int8_t power{};
    if(esp_wifi_get_max_tx_power(&power)==ESP_OK)tx=power/4.f;
    wifi_ps_type_t ps;
    if(esp_wifi_get_ps(&ps)==ESP_OK)
      power_save=ps==WIFI_PS_NONE?"NONE":ps==WIFI_PS_MIN_MODEM?"LIGHT":ps==WIFI_PS_MAX_MODEM?"HIGH":"Unknown";
  }
};
inline const char *reset_name(){
  switch(esp_reset_reason()){
    case ESP_RST_POWERON:return "Power on";
    case ESP_RST_EXT:return "External";
    case ESP_RST_SW:return "Software";
    case ESP_RST_PANIC:return "Panic";
    case ESP_RST_INT_WDT:return "Interrupt watchdog";
    case ESP_RST_TASK_WDT:return "Task watchdog";
    case ESP_RST_WDT:return "Watchdog";
    case ESP_RST_DEEPSLEEP:return "Deep sleep";
    case ESP_RST_BROWNOUT:return "Brownout";
    case ESP_RST_USB:return "USB";
    case ESP_RST_JTAG:return "JTAG";
    default:return "Other";
  }
}
inline const char *wake_name(){
  switch(esp_sleep_get_wakeup_cause()){
    case ESP_SLEEP_WAKEUP_TIMER:return "Timer";
    case ESP_SLEEP_WAKEUP_EXT0:case ESP_SLEEP_WAKEUP_EXT1:case ESP_SLEEP_WAKEUP_GPIO:return "GPIO";
    case ESP_SLEEP_WAKEUP_UNDEFINED:return "Not a sleep wake";
    default:return "Other";
  }
}
inline float model_current(const ActivitySnapshot &a) {
  return a.estimated_ma({hw[SLEEP_UA]/1000.f,hw[AWAKE_UA]/1000.f,hw[WIFI_UA]/1000.f,
                         hw[BLE_UA]/1000.f,hw[DISPLAY_UA]/1000.f,hw[BUZZER_UA]/1000.f});
}
inline void service_line(uint32_t seq,float voltage,float temperature,float raw){
  // Read-only, no credentials or OTA codes. A USB host is not a VBUS detector.
  if(usb_serial_jtag_is_connected()){
    std::printf("VM seq=%lu V=%.3f TMP112_C=%.2f ADC_mean=%.1f heap=%lu reset=%s wake=%s\n",
                static_cast<unsigned long>(seq),voltage,temperature,raw,
                static_cast<unsigned long>(esp_get_free_heap_size()),reset_name(),wake_name());
  }
}
}
