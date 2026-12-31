#pragma once
#include "esp_ota_ops.h"
#include "esphome/components/wifi/wifi_component.h"
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace voltmeter {
// Only the main loop touches this state. The HTTP task passes owned chunks.
class FirmwareUpload {
 public:
  static constexpr size_t CHUNK=8192;
  static constexpr uint32_t MAX_SIZE=0x1c0000;
  bool pending_reboot() const { return reboot_at_!=0; }
  bool reboot_due(uint64_t now) const { return reboot_at_ && now>=reboot_at_; }
  bool armed() const { return deadline_!=0; }
  bool arm(uint64_t now, unsigned pin) {
    if (pending_reboot() || armed() || pin<1000 || pin>9999) return false;
    // ESPHome applies NONE on the next loop. Request it before the first POST.
    if (!esphome::wifi::global_wifi_component->request_high_performance()) return false;
    pin_=std::to_string(pin);
    deadline_=now+60000;
    return true;
  }
  void cancel() {
    if (writing_) esp_ota_abort(handle_);
    // One request per armed session, including the code-only timeout.
    if (armed()) esphome::wifi::global_wifi_component->release_high_performance();
    writing_=false;
    deadline_=last_=offset_=size_=0;
    pin_.clear();
  }
  void expire(uint64_t now) {
    if (now>=deadline_ || (writing_ && now-last_>=15000)) cancel();
  }
  // Returns an error message on failure. ESP-IDF validates the complete image
  // before the boot selection changes. The USB image has no app header at 0.
  const char *write(uint64_t now,const std::string &pin,uint32_t offset,uint32_t size,
                    const std::vector<uint8_t> &chunk) {
    expire(now);
    if(!armed()) return "Request a new display code.";
    if(pin!=pin_) return fail("Wrong code. Request a new code.");
    if(offset!=offset_ || size>MAX_SIZE || size<288 || offset>=size || chunk.empty() ||
       chunk.size()>CHUNK || chunk.size()>size-offset || (writing_ && size_!=size))
      return fail("Invalid size or out-of-order data.");
    if(!writing_) {
      if(chunk.size()<288 || chunk[0]!=0xe9 || chunk[12]!=5 || chunk[13]!=0 || chunk[23]!=1 ||
         std::memcmp(chunk.data()+32,"\x32\x54\xcd\xab",4) ||
         std::memcmp(chunk.data()+80,"voltmeter",10))
        return fail("Expected a VoltMeter ESP32-C3 OTA file, not a USB image.");
      target_=esp_ota_get_next_update_partition(nullptr);
      if(!target_ || target_==esp_ota_get_running_partition() || size>target_->size ||
         esp_ota_begin(target_,OTA_WITH_SEQUENTIAL_WRITES,&handle_)!=ESP_OK)
        return fail("Cannot open the inactive partition.");
      writing_=true;
      size_=size;
      deadline_=now+120000;
    }
    if(esp_ota_write(handle_,chunk.data(),chunk.size())!=ESP_OK)return fail("Flash write failed.");
    last_=now;
    offset_+=chunk.size();
    if(offset_==size_) {
      writing_=false;  // esp_ota_end consumes the handle on success or failure.
      if(esp_ota_end(handle_)!=ESP_OK)return fail("Firmware validation failed.");
      if(esp_ota_set_boot_partition(target_)!=ESP_OK)return fail("Boot selection failed.");
      cancel();
      reboot_at_=now+1500;
    }
    return nullptr;
  }
 private:
  const char *fail(const char *error){cancel();return error;}
  std::string pin_;
  bool writing_{};
  const esp_partition_t *target_{};
  esp_ota_handle_t handle_{};
  uint32_t offset_{},size_{};
  uint64_t deadline_{},last_{},reboot_at_{};
};
}
