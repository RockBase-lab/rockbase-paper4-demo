#pragma once
#include <cstdint>
inline int64_t test_time=0;
inline int64_t esp_timer_get_time() { return test_time+=100; }
