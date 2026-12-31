#pragma once
#include "esphome/components/esp32_ble/ble.h"
#include "esphome/components/vm_ble/ble_commands.h"
#include "consumer_runtime.h"
#include <esp_bt.h>
#include <esp_gatts_api.h>
#include <esp_random.h>

namespace voltmeter {
// ESPHome owns the Bluedroid stack and delivers GAP/GATTS callbacks on its
// main loop. There is only one legacy advertising set. Normal reports are
// non-connectable. A physical CFG window may instead offer one secure link.
class VMRadio {
  enum class Phase : uint8_t { IDLE, CONFIGURING, STARTING, ACTIVE, STOPPING };
  Phase phase_{Phase::IDLE};
  bool pending_{}, cancel_{}, cfg_{}, used_{}, retiring_{};
  esp_ble_adv_params_t params_{};
  esp_power_level_t power_{ESP_PWR_LVL_P3};
  std::vector<uint8_t> frame_;
  BleSession session_;
  uint16_t characteristic_{};
  uint32_t pin_{};
  uint64_t deadline_{}, stop_by_{};
  static constexpr uint16_t APP_ID = 0x56;
  // 6f85b500-6ac8-44b2-9884-c7009c53a226, little-endian on air.
  static constexpr uint8_t UUID[] = {
    0x26,0xa2,0x53,0x9c,0x00,0xc7,0x84,0x98,0xb2,0x44,0xc8,0x6a,0x00,0xb5,0x85,0x6f
  };
  static auto *radio() { return esphome::esp32_ble::global_ble; }

  bool allowed() const { return cfg_ && !used_ && consumer.ble_setup_allowed(); }
  void release_radio() {
    // Don't cancel an asynchronous teardown when a new packet arrives.
    // ESPHome drains its old events after the before-disabled notification.
    retiring_ = radio()->is_active();
    radio()->disable();
  }
  void finish() {
    if (session_.connected() && consumer.ble_setup_allowed()) consumer.io.show_configuration();
    session_ = {};
    cfg_ = pending_ = false;
    used_ = true;
    pin_ = 0;
    release_radio();  // Dismantle the service and discard the session keys.
  }
  void fail() {
    ESP_LOGW("vm_ble", "BLE operation failed");
    if (cfg_) finish();
    else {
      pending_ = false;
      release_radio();
    }
  }
  void configure() {
    cancel_ = pending_ = false;
    phase_ = Phase::CONFIGURING;
    if (esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV, power_) != ESP_OK ||
        esp_ble_gap_config_adv_data_raw(frame_.data(), frame_.size()) != ESP_OK) fail();
  }
  void request_stop() {
    cancel_ = true;
    stop_by_ = voltmeter_now_ms() + 150;
    if (phase_ == Phase::ACTIVE) {
      phase_ = Phase::STOPPING;
      if (esp_ble_gap_stop_advertising() != ESP_OK) fail();
    }
  }
  void open() {
    cfg_ = true;
    cancel_ = false;
    deadline_ = voltmeter_now_ms() + 10000; // Bound asynchronous service setup.
    // The four-digit display shows the suffix of a fresh six-digit passkey.
    // One connection attempt only. No fixed PIN, no bonding, no local key file.
    pin_ = 1000 + esp_random() % 9000;
    uint8_t only_sc = ESP_BLE_ONLY_ACCEPT_SPECIFIED_AUTH_ENABLE;
    if (esp_ble_gap_set_security_param(ESP_BLE_SM_ONLY_ACCEPT_SPECIFIED_SEC_AUTH,
                                       &only_sc, sizeof(only_sc)) != ESP_OK ||
        esp_ble_gap_set_security_param(ESP_BLE_SM_SET_STATIC_PASSKEY,
                                       &pin_, sizeof(pin_)) != ESP_OK ||
        esp_ble_gatts_app_register(APP_ID) != ESP_OK) fail();
  }
  void offer_service() {
    frame_ = {2, 0x01, 0x06, 7, 0x09, 'V','M',' ','C','F','G', 17, 0x07};
    frame_.insert(frame_.end(), UUID, UUID + sizeof(UUID));
    power_ = ESP_PWR_LVL_P3;
    params_ = {};
    params_.adv_int_max = params_.adv_int_min = 160;
    params_.adv_type = ADV_TYPE_IND;
    params_.channel_map = ADV_CHNL_ALL;
    configure();
  }
 public:
  bool configuration_active() const { return cfg_; }
  void advertise(const std::vector<uint8_t> &packet, int dbm, unsigned interval_ms) {
    if (dbm < -12 || dbm > 9 || dbm % 3 || interval_ms < 100 || interval_ms > 500) return;
    if (cfg_) {
      if (consumer.ble_setup_allowed()) return;
      finish();
    }
    auto frame = bthome_frame(packet);
    if (frame.empty()) return;
    if (!retiring_) request_stop();
    frame_ = std::move(frame);
    power_ = static_cast<esp_power_level_t>(ESP_PWR_LVL_N0 + dbm / 3);
    params_ = {};
    params_.adv_int_max = params_.adv_int_min = interval_ms * 8 / 5; // 0.625 ms units.
    params_.adv_type = ADV_TYPE_NONCONN_IND;
    params_.channel_map = ADV_CHNL_ALL;
    pending_ = true;
  }
  void advertising_stop() {
    if (cfg_) return;
    pending_ = false;
    if (!retiring_) request_stop();
  }
  void tick(bool physical_cfg) {
    if (!physical_cfg) {
      if (cfg_) finish();
      used_ = false;
    }
    if (retiring_) return;
    if (cfg_) {
      const auto now = voltmeter_now_ms();
      if ((deadline_ && now >= deadline_) || session_.expired(now)) finish();
      return;
    }
    if (phase_ != Phase::IDLE) {
      // A missed GAP completion must not leave the controller on all night.
      if (cancel_ && voltmeter_now_ms() >= stop_by_) release_radio();
      return;
    }
    if (pending_ || (physical_cfg && !used_)) {
      if (!radio()->is_active()) radio()->enable();
      else if (pending_) configure();
      else open();
    } else if (radio()->is_active()) {
      // Wi-Fi may stay online for hours. Shut the whole BLE stack down
      // once the advertising stop event arrives and no work is queued.
      release_radio();
    }
  }
  void ble_before_disabled_event_handler() {
    if (cfg_) {
      used_ = true;
      if (session_.connected() && consumer.ble_setup_allowed()) consumer.io.show_configuration();
    }
    session_ = {};
    cfg_ = retiring_ = cancel_ = false;
    pin_ = characteristic_ = 0;
    phase_ = Phase::IDLE;
  }
  void gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *p) {
    switch (event) {
      case ESP_GAP_BLE_ADV_DATA_RAW_SET_COMPLETE_EVT:
        if (phase_ != Phase::CONFIGURING) return;
        if (cancel_) { phase_ = Phase::IDLE; return; }
        phase_ = Phase::STARTING;
        if (p->adv_data_raw_cmpl.status != ESP_BT_STATUS_SUCCESS ||
            esp_ble_gap_start_advertising(&params_) != ESP_OK) fail();
        break;
      case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
        if (phase_ != Phase::STARTING) return;
        if (p->adv_start_cmpl.status != ESP_BT_STATUS_SUCCESS) { fail(); return; }
        phase_ = Phase::ACTIVE;
        if (cfg_) deadline_ = 0;  // Now bounded by the remaining physical CFG window.
        if (cancel_) request_stop();
        break;
      case ESP_GAP_BLE_ADV_STOP_COMPLETE_EVT:
        if (p->adv_stop_cmpl.status != ESP_BT_STATUS_SUCCESS) fail();
        else phase_ = Phase::IDLE;
        break;
      case ESP_GAP_BLE_SEC_REQ_EVT: {
        auto &addr = p->ble_security.ble_req.bd_addr;
        esp_ble_gap_security_rsp(addr, allowed() && session_.pending() && session_.matches(addr));
        break;
      }
      case ESP_GAP_BLE_AUTH_CMPL_EVT: {
        auto &auth = p->ble_security.auth_cmpl;
        if (!allowed()) return;
        const bool secure = auth.success &&
                            (auth.auth_mode & ESP_LE_AUTH_REQ_SC_MITM) == ESP_LE_AUTH_REQ_SC_MITM;
        if (!session_.authenticate(auth.bd_addr, voltmeter_now_ms(), secure)) { finish(); return; }
        pin_ = 0;
        deadline_ = 0;
        consumer.io.show_configuration();
        break;
      }
      default: break;
    }
  }
  void gatts_event_handler(esp_gatts_cb_event_t event, esp_gatt_if_t iface, esp_ble_gatts_cb_param_t *p) {
    if (!allowed()) return;
    switch (event) {
      case ESP_GATTS_REG_EVT: {
        if (p->reg.app_id != APP_ID || p->reg.status != ESP_GATT_OK) { fail(); return; }
        esp_gatt_srvc_id_t service{};
        service.is_primary = true;
        service.id.uuid.len = ESP_UUID_LEN_128;
        std::memcpy(service.id.uuid.uuid.uuid128, UUID, sizeof(UUID));
        if (esp_ble_gatts_create_service(iface, &service, 3) != ESP_OK) fail();
        break;
      }
      case ESP_GATTS_CREATE_EVT: {
        esp_bt_uuid_t uuid{};
        uuid.len = ESP_UUID_LEN_128;
        std::memcpy(uuid.uuid.uuid128, UUID, sizeof(UUID));
        uuid.uuid.uuid128[12] = 1;
        esp_attr_control_t app{};
        app.auto_rsp = ESP_GATT_RSP_BY_APP;
        if (p->create.status != ESP_GATT_OK ||
            esp_ble_gatts_add_char(p->create.service_handle, &uuid, ESP_GATT_PERM_WRITE_ENC_MITM,
                                   ESP_GATT_CHAR_PROP_BIT_WRITE, nullptr, &app) != ESP_OK) fail();
        break;
      }
      case ESP_GATTS_ADD_CHAR_EVT:
        characteristic_ = p->add_char.attr_handle;
        if (p->add_char.status != ESP_GATT_OK || !characteristic_ ||
            esp_ble_gatts_start_service(p->add_char.service_handle) != ESP_OK) fail();
        break;
      case ESP_GATTS_START_EVT:
        if (p->start.status != ESP_GATT_OK) fail();
        else offer_service();
        break;
      case ESP_GATTS_CONNECT_EVT:
        if (!pin_ || !session_.connect(p->connect.remote_bda, p->connect.conn_id, voltmeter_now_ms())) {
          finish();
          return;
        }
        phase_ = Phase::IDLE;
        deadline_ = 0;
        consumer.io.show_status(std::to_string(pin_));
        if (esp_ble_set_encryption(p->connect.remote_bda, ESP_BLE_SEC_ENCRYPT_MITM) != ESP_OK) fail();
        break;
      case ESP_GATTS_DISCONNECT_EVT:
        finish();
        break;
      case ESP_GATTS_WRITE_EVT: {
        const auto &w = p->write;
        if (!w.need_rsp) return;
        esp_gatt_status_t result = ESP_GATT_INSUF_AUTHENTICATION;
        if (session_.can_write(w.bda, w.conn_id) && w.handle == characteristic_) {
          if (w.is_prep || w.offset) result = ESP_GATT_REQ_NOT_SUPPORTED;
          else if (!w.value || !w.len || w.len > 20) result = ESP_GATT_INVALID_ATTR_LEN;
          else result = ble_setting(std::string(reinterpret_cast<const char *>(w.value), w.len)) ?
                        ESP_GATT_OK : ESP_GATT_ERROR;
        }
        esp_ble_gatts_send_response(iface, w.conn_id, w.trans_id, result, nullptr);
        break;
      }
      default: break;
    }
  }
};
inline VMRadio vm_ble;
}
