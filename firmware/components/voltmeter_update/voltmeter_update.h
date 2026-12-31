#pragma once
#include "esphome/components/http_request/update/http_request_update.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/log.h"
#include <functional>
#include "esp_ota_ops.h"
#include "esp_attr.h"
#include "esp_system.h"
#include "esphome/core/defines.h"
#include <cstring>

namespace esphome::voltmeter_update {
// Re-publish the last successful check after timer wakeups without doing HTTPS
// on every report. A reset/new firmware invalidates this RAM-only cache.
RTC_DATA_ATTR static char cached_latest[128]{};

class ManagedUpdate : public update::UpdateEntity, public Component {
 public:
  void set_source(http_request::HttpRequestUpdate *source){source_=source;}
  void set_guards(std::function<bool()> check, std::function<bool()> begin, std::function<void()> end){
    check_allowed_=std::move(check);begin_=std::move(begin);end_=std::move(end);
  }
  void setup() override {
    if(esp_reset_reason()!=ESP_RST_DEEPSLEEP)cached_latest[0]=0;
    if(cached_latest[0]&&std::memchr(cached_latest,0,sizeof(cached_latest))){
      update_info_.current_version=ESPHOME_PROJECT_VERSION;
      update_info_.latest_version=cached_latest;
      update_info_.title="VoltMeter";
      state_=update_info_.latest_version==update_info_.current_version?update::UPDATE_STATE_NO_UPDATE:update::UPDATE_STATE_AVAILABLE;
      publish_state();
    }
    source_->add_on_state_callback([this](){
      update_info_=source_->update_info;
      state_=source_->state;
      if((state_==update::UPDATE_STATE_AVAILABLE||state_==update::UPDATE_STATE_NO_UPDATE)&&
         !update_info_.latest_version.empty()&&update_info_.latest_version.size()<sizeof(cached_latest)){
        std::memcpy(cached_latest,update_info_.latest_version.c_str(),update_info_.latest_version.size()+1);
      }
      if(active_&&state_==update::UPDATE_STATE_AVAILABLE){
        active_=false;
        wifi::global_wifi_component->release_high_performance();
        if(end_)end_();
      }
      publish_state();
    });
  }
  void check() override {
    if(check_allowed_&&check_allowed_())source_->check();
  }
  void perform(bool force) override {
    (void)force; // A force request must never bypass the release and power gates.
    if(state_!=update::UPDATE_STATE_AVAILABLE||source_->state!=update::UPDATE_STATE_AVAILABLE||active_||(!begin_||!begin_())){
      ESP_LOGW("voltmeter_update","Tap SHOW, wait for the update check, then install on a healthy supply");
      return;
    }
    if(!wifi::global_wifi_component->request_high_performance()){
      if(end_)end_();
      return;
    }
    active_=true;
    source_->perform(false);
  }
 private:
  http_request::HttpRequestUpdate *source_{};
  bool active_{};
  std::function<bool()> check_allowed_,begin_;
  std::function<void()> end_;
};
}
