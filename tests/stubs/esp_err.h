#pragma once
using esp_err_t = int;
constexpr int ESP_OK=0, ESP_FAIL=-1, ESP_ERR_INVALID_ARG=1, ESP_ERR_INVALID_STATE=2,
 ESP_ERR_INVALID_SIZE=3, ESP_ERR_NO_MEM=4, ESP_ERR_TIMEOUT=5, ESP_ERR_NOT_SUPPORTED=6;
inline const char* esp_err_to_name(int e) { return e ? "ERROR" : "ESP_OK"; }
