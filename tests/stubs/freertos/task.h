#pragma once
#include "esp_timer.h"
inline void vTaskDelay(int ticks) { test_time+=ticks*1000; }
