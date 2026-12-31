#pragma once
#include "esphome/core/component.h"
#include "esphome/components/i2c/i2c.h"
#include "driver/gpio.h"
#include "display_protocol.h"
#include "rtc_schedule.h"
#include "esp_sleep.h"
#include "esphome/components/deep_sleep/deep_sleep_component.h"
#include <algorithm>
namespace esphome::display_hourly {
class DisplayHourly : public Component, public i2c::I2CDevice {
 public:
  void set_sleep_component(deep_sleep::DeepSleepComponent *sleep) { this->sleep_ = sleep; }
  void on_powerdown() override {
    // Capture and arm the SAME polarity after teardown, so a short tap that
    // ends during ROM boot is distinguishable from a release-only wake.
    gpio_set_direction(GPIO_NUM_5, GPIO_MODE_INPUT);
    const bool held = gpio_get_level(GPIO_NUM_5) == 0;
    voltmeter_schedule.wait_release = held;
    esp_deep_sleep_enable_gpio_wakeup(1ULL << 5, held ? ESP_GPIO_WAKEUP_GPIO_HIGH : ESP_GPIO_WAKEUP_GPIO_LOW);
    if (this->sleep_ != nullptr)
      this->sleep_->set_sleep_duration(voltmeter::remaining_ms(voltmeter_schedule, voltmeter_now_ms()));
  }
  void setup() override { this->off(); }
  void on_shutdown() override { this->off(); }
  // Only the timed SHOW sequence delays radio startup and sleep.
  bool is_pending() const { return this->mode_ == Mode::READINGS; }
  // Commanded supply state, including the 20 ms power-up interval.
  bool is_powered() const { return this->mode_ != Mode::OFF; }
  void off() {
    this->cancel_timeout("display_power");
    this->cancel_timeout("display_temperature");
    this->cancel_timeout("display_off");
    // Disable the bus BEFORE removing power, independent of I2C responsiveness.
    gpio_set_direction(GPIO_NUM_21, GPIO_MODE_OUTPUT);
    gpio_set_level(GPIO_NUM_21, 0);
    gpio_set_direction(GPIO_NUM_20, GPIO_MODE_OUTPUT);
    gpio_set_level(GPIO_NUM_20, 0);
    this->mode_ = Mode::OFF;
  }
  void show_readings(float value, float temperature, unsigned brightness_pct = 25,
                     unsigned duration_ms = 3000, unsigned current_ma = 15) {
    this->temperature_ = temperature;
    // IS31FL3730 Rev. D, tables 6 and 7. Round to the nearest 1/128 duty.
    // Select only the three supported row currents. Invalid inputs use 5 mA.
    const uint8_t pwm = (std::clamp(brightness_pct, 1U, 100U) * 128 + 50) / 100;
    const uint8_t current = current_ma == 15 ? 0x0a : current_ma == 10 ? 0x09 : 0x08;
    this->show_(voltmeter::voltage_segments(value), pwm, std::clamp(duration_ms, 1000U, 8000U), current);
  }
  void show_configuration() { this->show_status("CFG"); }
  void show_status(const std::string &text) {
    this->show_(voltmeter::status_segments(text), 32, 0);
  }
 protected:
  enum class Mode : uint8_t { OFF, READINGS, STATUS_STARTING, STATUS };
  void show_(std::array<uint8_t, 8> bytes, uint8_t pwm, uint32_t duration, uint8_t current = 0x08) {
    for (auto &value : bytes) value = voltmeter::driver_segments(value);
    if (!duration && (this->mode_ == Mode::STATUS_STARTING || this->mode_ == Mode::STATUS)) {
      if (this->frame_ == bytes) return;
      this->frame_ = bytes;
      // The pending power-up callback always reads the latest frame.
      if (this->mode_ == Mode::STATUS && !this->write_frame_()) this->fail_();
      return;
    }
    this->off();
    this->frame_ = bytes;
    this->mode_ = duration ? Mode::READINGS : Mode::STATUS_STARTING;
    gpio_set_level(GPIO_NUM_20, 1);
    this->set_timeout("display_power", 20, [this, pwm, duration, current]() {
      gpio_set_level(GPIO_NUM_21, 1);
      // Reset blanks all LEDs. Leave shutdown before setting PWM: the
      // datasheet warns restart resets PWM. Load visible data only afterwards.
      bool ok = this->reg_(0xff, 0) && this->reg_(0x00, 0x88) &&
                (duration ? this->reg_(0x0d, current) : this->reg_(0x0d, 0x08)) &&  // Status always 5 mA.
                this->reg_(0x00, 0x08) &&  // Matrix2 enabled, still blank
                this->reg_(0x19, pwm) &&
                this->write_frame_();
      if (!ok) { this->fail_(); return; }
      if (duration) this->set_timeout("display_temperature", duration, [this, duration]() {
        this->frame_ = voltmeter::temperature_segments(this->temperature_);
        for (auto &value : this->frame_) value = voltmeter::driver_segments(value);
        if (!this->write_frame_()) { this->fail_(); return; }
        this->set_timeout("display_off", duration, [this]() { this->off(); });
      });
      else this->mode_ = Mode::STATUS;
    });
  }
  bool write_frame_() {
    return this->write_register(0x0e, this->frame_.data(), this->frame_.size()) == i2c::ERROR_OK &&
           this->reg_(0x0c, 0);
  }
  void fail_() { this->status_set_warning(); this->off(); }
  bool reg_(uint8_t reg, uint8_t value) {
    return this->write_register(reg, &value, 1) == i2c::ERROR_OK;
  }
  float temperature_{NAN};
  Mode mode_{Mode::OFF};
  std::array<uint8_t, 8> frame_{};
  deep_sleep::DeepSleepComponent *sleep_{nullptr};
};
}
