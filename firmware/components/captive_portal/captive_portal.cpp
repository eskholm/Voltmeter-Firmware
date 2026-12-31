#include "captive_portal.h"
#ifdef USE_CAPTIVE_PORTAL
#include "esphome/core/log.h"
#include "esphome/core/application.h"
#include "esphome/core/helpers.h"
#include "esphome/core/string_ref.h"
#include "esphome/components/wifi/scan_list.h"
#include "esphome/components/wifi/wifi_component.h"
#ifdef USE_PROVISIONING
#include "esphome/components/provisioning/provisioning.h"
#endif
#include "captive_index.h"
#include "settings_store.h"
#include "portal_service.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_wifi.h"
#include "esp_timer.h"
#include "esp_system.h"
#include <charconv>

namespace esphome::captive_portal {

static const char *const TAG = "captive_portal";

// ESP-IDF owns req on the HTTP task's stack until handleRequest returns.
// Only owned inputs and a result cross tasks. Never pass req to defer().
void CaptivePortal::reply_on_loop_(AsyncWebServerRequest *req, std::function<LoopReply()> work) {
  struct Pending {
    SemaphoreHandle_t ready{xSemaphoreCreateBinary()};
    std::atomic<bool> claimed{false};
    LoopReply reply{500, "Configuration unavailable"};
    ~Pending() {
      if (ready != nullptr) vSemaphoreDelete(ready);
    }
  };
  auto pending = std::make_shared<Pending>();
  if (pending->ready == nullptr) {
    req->send(500, "text/plain", "Configuration busy");
    return;
  }
  this->defer([pending, work = std::move(work)]() {
    if (pending->claimed.exchange(true)) return;  // Handler timed out before work started.
    pending->reply = work();
    xSemaphoreGive(pending->ready);
  });
  // Never wait indefinitely: HTTP shutdown may itself be waiting for this task.
  if (xSemaphoreTake(pending->ready, pdMS_TO_TICKS(1000)) != pdTRUE) {
    const bool started = pending->claimed.exchange(true);
    req->send(500, "text/plain", started ? "Result unknown. Check status before retrying." : "Request cancelled.");
    return;
  }
  const auto &reply = pending->reply;
  auto *response = req->beginResponse(reply.code, reply.type, reply.body);
  response->addHeader("Cache-Control", "no-store");
  req->send(response);
}

void CaptivePortal::handle_config(AsyncWebServerRequest *request) {
  AsyncResponseStream *stream = request->beginResponseStream(ESPHOME_F("application/json"));
  stream->addHeader(ESPHOME_F("cache-control"), ESPHOME_F("no-store"));
  char mac_s[MAC_ADDRESS_PRETTY_BUFFER_SIZE];
  const char *mac_str = get_mac_address_pretty_into_buffer(mac_s);
#ifdef USE_ESP8266
  stream->print(ESPHOME_F("{\"mac\":\""));
  stream->print(mac_str);
  stream->print(ESPHOME_F("\",\"name\":\""));
  stream->print(App.get_name().c_str());
  stream->print(ESPHOME_F("\",\"aps\":[{}"));
#else
  stream->printf(R"({"mac":"%s","name":"%s","aps":[{})", mac_str, App.get_name().c_str());
#endif

  // An SSID can contain a " or \ that would break the JSON, so escape it before writing it out. An SSID is at most
  // 32 bytes (IEEE 802.11), so this is large enough that nothing is ever dropped. Reused for every scan result.
  char escaped_ssid[32 * JSON_ESCAPE_MAX_EXPANSION + 1];
  {
    // Invariant: only bounded in-memory work under the lock; the network send
    // happens later in request->send()
    wifi::ScanResultsLock lock(wifi::global_wifi_component);
    const auto &results = wifi::global_wifi_component->get_scan_result();
    for (const auto &scan : results) {
      bool with_auth = false;
      if (!wifi::should_show_scan_entry(results, scan, with_auth))
        continue;

      json_escape_into_buffer(escaped_ssid, scan.get_ssid());
#ifdef USE_ESP8266
      stream->print(ESPHOME_F(",{\"ssid\":\""));
      stream->print(escaped_ssid);
      stream->print(ESPHOME_F("\",\"rssi\":"));
      stream->print(scan.get_rssi());
      stream->print(ESPHOME_F(",\"lock\":"));
      stream->print(with_auth);
      stream->print(ESPHOME_F("}"));
#else
      stream->printf(R"(,{"ssid":"%s","rssi":%d,"lock":%d})", escaped_ssid, scan.get_rssi(), with_auth);
#endif
    }
  }
  stream->print(ESPHOME_F("]}"));
  request->send(stream);
}
void CaptivePortal::handle_wifisave(AsyncWebServerRequest *request) {
  const auto ssid = request->arg("ssid");
  const auto psk = request->arg("psk");
  const bool raw_psk_invalid=psk.size()==64 && psk.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos;
  if(ssid.empty()||ssid.size()>32||ssid.find('\0')!=std::string::npos||psk.find('\0')!=std::string::npos||psk.size()>64||(!psk.empty()&&psk.size()<8)||raw_psk_invalid) {
    request->send(400,"text/plain","Invalid Wi-Fi network or password");return;
  }
  const auto session=token_;
  this->reply_on_loop_(request, [this,ssid,psk,session]() -> LoopReply {
    if(!this->active_||session!=token_)return {403,"Configuration closed"};
    // Same no-compiled-STA preference as WiFiComponent::start(). Its
    // save_wifi_sta() may immediately connect before the setup session closes.
    // Let the runtime close the portal before it starts a station instead.
    wifi::SavedWifiSettings saved{};
    std::memcpy(saved.ssid,ssid.c_str(),ssid.size());
    std::memcpy(saved.password,psk.c_str(),psk.size());
    auto pref=global_preferences->make_preference<wifi::SavedWifiSettings>(88491487UL,true);
    if(!pref.save(&saved)||!global_preferences->sync())return {500,"Wi-Fi save failed"};
    if(voltmeter::portal_service.action)voltmeter::portal_service.action("wifi_saved");
    return {200,"Wi-Fi saved. Rejoin your home Wi-Fi and check the display. HA15 starts first-time setup."};
  });
}

void CaptivePortal::setup() {
  // Disable loop by default - will be enabled when captive portal starts
  this->disable_loop();
  voltmeter::portal_service.upload_busy=[this](){return upload_.armed()||upload_.pending_reboot();};
  voltmeter::portal_service.lan=[this](bool connected){
    const auto now=esp_timer_get_time()/1000ULL;
    if(upload_.reboot_due(now))esp_restart();
    if(!connected)upload_.cancel();
    else upload_.expire(now);
    if(connected && check_boot_ && voltmeter::portal_service.update_power()){
      esp_ota_img_states_t state{};
      const auto *running=esp_ota_get_running_partition();
      if(esp_ota_get_state_partition(running,&state)==ESP_OK && state==ESP_OTA_IMG_PENDING_VERIFY){
        if(esp_ota_mark_app_valid_cancel_rollback()!=ESP_OK)
          ESP_LOGE(TAG,"Could not confirm running firmware");
        else voltmeter::portal_service.updated();
      }
      check_boot_=false;
    }
    if(connected&&!this->active_)this->begin_http_(true);
    else if(!connected&&this->active_&&this->lan_)this->end();
  };
#ifdef USE_PROVISIONING
  // The captive portal is a provisioning surface: once the provisioning window
  // has closed, stop serving it. WiFi's own closed-callback shuts down the
  // access point the portal runs on, and the gated fallback in WiFiComponent's
  // loop() ensures neither is started again afterwards.
  if (provisioning::global_provisioning_manager != nullptr) {
    provisioning::global_provisioning_manager->add_on_closed_callback([this]() {
      if (this->active_) {
        ESP_LOGD(TAG, "Provisioning window closed; stopping captive portal");
        this->end();
      }
    });
  }
#endif
}
void CaptivePortal::begin_http_(bool lan) {
  this->lan_=lan;
  char token[33];snprintf(token,sizeof(token),"%08x%08x%08x%08x",unsigned(random_uint32()),unsigned(random_uint32()),unsigned(random_uint32()),unsigned(random_uint32()));token_=token;
  this->base_->init();
  if (!this->initialized_) {
    this->base_->add_handler_without_auth(this);
  }

  this->initialized_=true;
  this->active_=true;
}

void CaptivePortal::start() {
  if(this->active_)return;
  voltmeter::portal_service.close=[this](){if(this->active_)this->end();};
  // On ESP32, ESPHome 2026.10.1 retains ap_setup_ across disable().
  // Recover the existing RAM AP on a return to CFG in the same wake.
  voltmeter::portal_service.resume=[this](){
    if(this->active_)return true;
    auto *radio=wifi::global_wifi_component;
    radio->set_ap_timeout(0);
    const auto ap=radio->get_ap();
    const auto name=ap.get_ssid();
    wifi_config_t config{};
    if(esp_wifi_set_mode(WIFI_MODE_APSTA)!=ESP_OK ||
       esp_wifi_get_config(WIFI_IF_AP,&config)!=ESP_OK ||
       name.size()>sizeof(config.ap.ssid) ||
       std::memcmp(config.ap.ssid,name.c_str(),name.size())!=0)return false;
    this->start();
    return true;
  };
  this->begin_http_(false);
  network::IPAddress ip = wifi::global_wifi_component->wifi_soft_ap_ip();

#if defined(USE_ESP32)
  // Create DNS server instance for ESP-IDF
  this->dns_server_ = make_unique<DNSServer>();
  this->dns_server_->start(ip);
#elif defined(USE_ARDUINO)
  this->dns_server_ = make_unique<DNSServer>();
  this->dns_server_->setErrorReplyCode(DNSReplyCode::NoError);
  this->dns_server_->start(53, ESPHOME_F("*"), ip);
#endif



  // Enable loop() now that captive portal is active
  this->enable_loop();

  ESP_LOGV(TAG, "Captive portal started");
}

void CaptivePortal::handleBody(AsyncWebServerRequest *req,uint8_t *data,size_t len,size_t index,size_t total){
  if(index==0)chunk_.clear();
  if(!active_||!lan_||total>voltmeter::FirmwareUpload::CHUNK||index!=chunk_.size()||len>total-index)return;
  chunk_.insert(chunk_.end(),data,data+len);
}

void CaptivePortal::handleRequest(AsyncWebServerRequest *req) {
  if(!this->active_){req->send(403,"text/plain","Configuration closed");return;}
#ifdef USE_ESP32
  char url_buf[AsyncWebServerRequest::URL_BUF_SIZE];
  StringRef url = req->url_to(url_buf);
#else
  const auto &url = req->url();
#endif
  if(lan_){
    const bool read=req->method()==HTTP_GET && (url==ESPHOME_F("/")||url==ESPHOME_F("/status"));
    const bool write=req->method()==HTTP_POST && (url==ESPHOME_F("/settings/save")||url==ESPHOME_F("/temperature")||url==ESPHOME_F("/radio")||url==ESPHOME_F("/hardware")||url==ESPHOME_F("/ota/code")||url==ESPHOME_F("/ota/write"));
    if(!read&&!write){req->send(404,"text/plain","Unavailable on LAN");return;}
    const auto origin=req->get_header("Origin");
    const auto host=req->get_header("Host");
    if(origin&&(!host||*origin!="http://"+*host)){req->send(403,"text/plain","Cross-origin request rejected");return;}
  }
  if(url==ESPHOME_F("/ota/write")){
    auto data=std::move(chunk_);
    const auto auth=req->get_header("X-VM-Token");
    const auto pin=req->get_header("X-VM-Code");
    const auto offset=req->get_header("X-VM-Offset");
    const auto size=req->get_header("X-VM-Size");
    const auto type=req->get_header("Content-Type");
    auto decimal=[](const auto &v){
      return v && !v->empty() && v->size()<=7 && v->find_first_not_of("0123456789")==std::string::npos;
    };
    if(!lan_||req->method()!=HTTP_POST||!auth||*auth!=token_||!type||*type!="application/octet-stream"||
       !decimal(pin)||!decimal(offset)||!decimal(size)||data.empty()||data.size()!=req->contentLength()){
      req->send(400,"text/plain","Invalid upload request");return;
    }
    this->reply_on_loop_(req,[this,session=token_,pin=*pin,offset=std::strtoul(offset->c_str(),nullptr,10),
                              size=std::strtoul(size->c_str(),nullptr,10),data=std::move(data)]() -> LoopReply {
      if(!active_||!lan_||session!=token_||!voltmeter::portal_service.update_power())
        return {403,"Update window closed"};
      const auto *error=upload_.write(esp_timer_get_time()/1000ULL,pin,offset,size,data);
      if(error)return {400,error};
      if(upload_.pending_reboot()){
        this->set_timeout("ota_reboot",1500,[](){esp_restart();});
        return {200,"Verified. Restarting. Check the firmware revision after reconnecting."};
      }
      return {200,"OK"};
    });return;
  }
  // All writes require POST and the current session token; read paths
  // never mutate settings. Work touching shared state/NVS runs on the main loop.
  if(req->method()==HTTP_POST && req->arg("token")!=token_) {
    req->send(403,"text/plain","Configuration token expired; reload the page");return;
  }
  if(lan_&&url==ESPHOME_F("/ota/code")&&req->method()==HTTP_POST){
    this->reply_on_loop_(req,[this,session=token_]() -> LoopReply {
      if(!active_||!lan_||session!=token_)return {403,"Connection closed"};
      if(upload_.armed()||upload_.pending_reboot())return {409,"An update or code is already active."};
      const unsigned pin=1000+random_uint32()%9000;
      if(!voltmeter::portal_service.display_code(pin))return {409,"Tap SHOW and wait for the temperature display to finish, then retry."};
      if(!upload_.arm(esp_timer_get_time()/1000ULL,pin))
        return {503,"Could not start OTA Wi-Fi mode. Tap SHOW and try again."};
      return {200,"Enter the four digits on the device within 60 seconds."};
    });return;
  }
  if(url==ESPHOME_F("/status")) {
    this->reply_on_loop_(req, [this,session=token_]() -> LoopReply {
      if(!active_||session!=token_||!voltmeter::portal_service.status)return {403,"Configuration closed"};
      auto body=voltmeter::portal_service.status();body.pop_back();
      body+=std::string(",\"lan\":")+(lan_?"true":"false")+",\"trim\":"+std::to_string(voltmeter::temperature_tenths/10.f);
      body+=",\"token\":"+voltmeter::json_string(token_)+"}";
      return {200,std::move(body),"application/json"};
    });return;
  }
  if(url==ESPHOME_F("/radio")&&req->method()==HTTP_POST){
    auto mode=req->arg("mode");
    voltmeter::RadioMode parsed;
    if(!voltmeter::parse_radio_mode(mode,parsed)){req->send(400,"text/plain","Invalid radio mode");return;}
    this->reply_on_loop_(req,[this,session=token_,mode]() -> LoopReply {
      bool ok=active_&&session==token_&&voltmeter::portal_service.radio&&voltmeter::portal_service.radio(mode);
      return {ok?200:503,ok?"Radio mode saved":"Radio mode not saved"};
    });return;
  }
  if(url==ESPHOME_F("/hardware")&&req->method()==HTTP_POST){
    auto integer=[](const std::string &text,auto &out){
      if(text.empty()||text.size()>7)return false;
      const auto end=text.data()+text.size();
      const auto result=std::from_chars(text.data(),end,out);
      return result.ec==std::errc{}&&result.ptr==end;
    };
    unsigned key{};
    int value{};
    if(!integer(req->arg("key"),key)||!integer(req->arg("value"),value)){
      req->send(400,"text/plain","Invalid hardware setting");return;
    }
    this->reply_on_loop_(req,[this,session=token_,key,value]() -> LoopReply {
      if(!active_||session!=token_)return {403,"Configuration closed"};
      if(upload_.armed()||upload_.pending_reboot())return {409,"Firmware update in progress"};
      bool ok=voltmeter::portal_service.hardware&&voltmeter::portal_service.hardware(key,value);
      return {ok?200:409,ok?"Hardware setting saved":"Hardware setting not saved. Check the range and step."};
    });return;
  }
  if(url==ESPHOME_F("/temperature")&&req->method()==HTTP_POST){
    auto text=req->arg("offset");
    char *end=nullptr;
    const float value=std::strtof(text.c_str(),&end);
    if(text.empty()||end!=text.c_str()+text.size()||!std::isfinite(value)||std::abs(value)>10){
      req->send(400,"text/plain","Invalid offset");return;
    }
    this->reply_on_loop_(req,[this,session=token_,value]() -> LoopReply {
      bool ok=active_&&session==token_&&voltmeter::portal_service.trim&&voltmeter::portal_service.trim(value);
      return {ok?200:503,ok?"Temperature offset saved":"Offset not saved"};
    });return;
  }
  if(url==ESPHOME_F("/settings/save")&&req->method()==HTTP_POST) {
    voltmeter::UserSettings s{};bool valid=true;
    const auto mode=req->arg("mode");
    if(mode=="12")s.mode=12;else if(mode=="24")s.mode=24;else valid=false;
    valid &= voltmeter::parse_voltage(req->arg("warning12"),s.warning12);
    valid &= voltmeter::parse_voltage(req->arg("critical12"),s.critical12);
    valid &= voltmeter::parse_voltage(req->arg("warning24"),s.warning24);
    valid &= voltmeter::parse_voltage(req->arg("critical24"),s.critical24);
    const auto minutes=req->arg("report_minutes");
    if(minutes.empty()||minutes.size()>4||minutes.find_first_not_of("0123456789")!=std::string::npos)valid=false;
    else s.report_minutes=static_cast<uint16_t>(std::strtoul(minutes.c_str(),nullptr,10));
    const auto audible=req->arg("audible");if(audible!="0"&&audible!="1")valid=false;s.audible=audible=="1";
    const auto name=req->arg("name");if(name.empty()||name.size()>32||name.find('\0')!=std::string::npos)valid=false;else std::memcpy(s.name,name.c_str(),name.size()+1);
    if(!valid||!voltmeter::valid_settings(s)){req->send(400,"text/plain","Not saved. Choose 12 V or 24 V. Critical + hysteresis must remain below Warning. Check voltage ranges, name and interval.");return;}
    const auto session=token_;
    this->reply_on_loop_(req, [this,s,session]() -> LoopReply {
      bool ok=active_&&session==token_&&voltmeter::portal_service.save&&voltmeter::portal_service.save(s);
      return {ok?200:503,ok?"Settings saved":"Save failed; reload status and retry"};
    });return;
  }
  if(url==ESPHOME_F("/action")&&req->method()==HTTP_POST) {
    const auto action=req->arg("action");const auto session=token_;
    this->reply_on_loop_(req, [this,action,session]() -> LoopReply {
      bool ok=active_&&session==token_&&voltmeter::portal_service.action&&voltmeter::portal_service.action(action);
      return {ok?200:409,ok?"Action accepted. Check status for the result.":"Action unavailable or busy"};
    });return;
  }
  if (url == ESPHOME_F("/config.json")) {
    this->handle_config(req);
    return;
  } else if (url == ESPHOME_F("/wifisave") && req->method()==HTTP_POST) {
    this->handle_wifisave(req);
    return;
  }

  // All other requests get the captive portal page
  // This includes OS captive portal detection endpoints which will trigger
  // the captive portal when they don't receive their expected responses
#ifndef USE_ESP8266
  auto *response = req->beginResponse(200, ESPHOME_F("text/html"), INDEX_GZ, sizeof(INDEX_GZ));
#else
  auto *response = req->beginResponse_P(200, ESPHOME_F("text/html"), INDEX_GZ, sizeof(INDEX_GZ));
#endif
#ifdef USE_CAPTIVE_PORTAL_GZIP
  response->addHeader(ESPHOME_F("Content-Encoding"), ESPHOME_F("gzip"));
#else
  response->addHeader(ESPHOME_F("Content-Encoding"), ESPHOME_F("br"));
#endif
  response->addHeader("Cache-Control","no-store");
  response->addHeader("X-Frame-Options","DENY");
  req->send(response);
}

CaptivePortal::CaptivePortal(web_server_base::WebServerBase *base) : base_(base) { global_captive_portal = this; }
float CaptivePortal::get_setup_priority() const {
  // Before WiFi
  return setup_priority::WIFI + 1.0f;
}
void CaptivePortal::dump_config() { ESP_LOGCONFIG(TAG, "Captive Portal:"); }

CaptivePortal *global_captive_portal = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

}  // namespace esphome::captive_portal

#endif
