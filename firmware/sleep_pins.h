#pragma once
#include "driver/gpio.h"
#include "esp_system.h"
#include "esp_sleep.h"
#include <cmath>
// Hold only explicitly safe outputs. No GPIO8/9 boot-strap pull changes.
static inline void voltmeter_release_holds() {
  gpio_deep_sleep_hold_dis();
  // GPIO18/19 remain owned by the native USB Serial/JTAG peripheral.
  // GPIO20/21 now control the display; disable the bus before its supply.
  gpio_config_t cfg{};
  cfg.pin_bit_mask = (1ULL << 20) | (1ULL << 21);
  cfg.mode = GPIO_MODE_OUTPUT;
  cfg.pull_up_en = GPIO_PULLUP_DISABLE;
  cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
  cfg.intr_type = GPIO_INTR_DISABLE;
  gpio_hold_dis(GPIO_NUM_20);
  gpio_hold_dis(GPIO_NUM_21);
  gpio_set_level(GPIO_NUM_21, 0);
  gpio_set_level(GPIO_NUM_20, 0);
  gpio_config(&cfg);
  gpio_hold_dis(GPIO_NUM_5);
  cfg.pin_bit_mask = (1ULL << 5);
  cfg.mode = GPIO_MODE_INPUT;
  gpio_config(&cfg);
  // The removed selector leaves GPIO4 unused. Disable its floating digital input.
  gpio_hold_dis(GPIO_NUM_4);
  gpio_set_direction(GPIO_NUM_4,GPIO_MODE_DISABLE);
  gpio_pullup_dis(GPIO_NUM_4);gpio_pulldown_en(GPIO_NUM_4);
  for (const auto pin : {GPIO_NUM_1, GPIO_NUM_3, GPIO_NUM_6, GPIO_NUM_7, GPIO_NUM_10, GPIO_NUM_20, GPIO_NUM_21})
    gpio_hold_dis(pin);
}
static inline void voltmeter_hold_sleep_pins() {
  for (const auto pin : {GPIO_NUM_6, GPIO_NUM_7, GPIO_NUM_10, GPIO_NUM_20, GPIO_NUM_21}) {
    gpio_set_direction(pin, GPIO_MODE_OUTPUT);
    gpio_set_level(pin, (pin == GPIO_NUM_10) ? 1 : 0);
    gpio_hold_en(pin);
  }
  for (const auto pin : {GPIO_NUM_1, GPIO_NUM_3}) {
    gpio_set_direction(pin, GPIO_MODE_INPUT);  // Release I2C; do not fight pullups.
    gpio_pullup_dis(pin);
    gpio_pulldown_dis(pin);
    gpio_hold_en(pin);
  }
  gpio_set_direction(GPIO_NUM_4,GPIO_MODE_DISABLE);
  gpio_pullup_dis(GPIO_NUM_4);gpio_pulldown_en(GPIO_NUM_4);gpio_hold_en(GPIO_NUM_4);
  gpio_deep_sleep_hold_en();
}
