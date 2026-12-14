#pragma once
#include "esp_err.h"
#include <cstdint>
using gpio_num_t=int;
constexpr int GPIO_NUM_1=1, GPIO_NUM_2=2, GPIO_NUM_4=4, GPIO_NUM_5=5, GPIO_NUM_6=6, GPIO_NUM_46=46;
constexpr int GPIO_MODE_OUTPUT=1, GPIO_MODE_INPUT=0, GPIO_PULLUP_ENABLE=1,
 GPIO_PULLUP_DISABLE=0, GPIO_PULLDOWN_ENABLE=1;
#define GPIO_IS_VALID_OUTPUT_GPIO(x) ((x)>=0 && (x)<49)
#define GPIO_IS_VALID_GPIO(x) GPIO_IS_VALID_OUTPUT_GPIO(x)
struct gpio_config_t { uint64_t pin_bit_mask; int mode, pull_up_en, pull_down_en; };
inline int test_dc=1;
inline bool test_busy=false;
inline int gpio_set_level(int pin, int value) { if(pin==4) test_dc=value; return ESP_OK; }
inline int gpio_get_level(int) { return test_busy ? 1 : 0; }
inline int gpio_config(const gpio_config_t*) { return ESP_OK; }
inline void gpio_hold_dis(int) {}
inline void gpio_hold_en(int) {}
