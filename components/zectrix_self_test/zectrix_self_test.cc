#include "zectrix_self_test.h"

#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "acoustic_selftest.h"
#include "audio_codec.h"
#include "driver/gpio.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "zectrix_board.h"
#include "zectrix_board_config.h"

namespace {

constexpr char kTag[] = "zectrix_test";
constexpr int kRfRequiredHits = 3;
constexpr int64_t kInteractiveTimeoutUs = 60LL * 1000 * 1000;

void SetText(char* target, size_t size, const char* format, ...) {
    va_list args;
    va_start(args, format);
    std::vsnprintf(target, size, format, args);
    va_end(args);
}

ZectrixTestUpdate MakeUpdate(ZectrixTestId id, ZectrixTestState state,
                             const char* hint) {
    ZectrixTestUpdate update;
    update.id = id;
    update.state = state;
    SetText(update.title, sizeof(update.title), "%s TEST",
            ZectrixSelfTest::Name(id));
    SetText(update.hint, sizeof(update.hint), "%s", hint ? hint : "");
    return update;
}

void Publish(const ZectrixSelfTest::UpdateCallback& callback,
             const ZectrixTestUpdate& update) {
    if (callback) {
        callback(update);
    }
}

bool IsCancelOrShutdown(ZectrixBoard* board, TickType_t timeout,
                        ZectrixTestResult* result,
                        ZectrixButtonEvent* received = nullptr) {
    ZectrixButtonEvent event;
    if (!board->WaitButton(&event, timeout)) {
        return false;
    }
    if (received != nullptr) {
        *received = event;
    }
    if (ZectrixBoard::IsShutdown(event)) {
        *result = ZectrixTestResult::kShutdown;
        return true;
    }
    if (ZectrixBoard::IsBack(event)) {
        *result = ZectrixTestResult::kCancelled;
        return true;
    }
    return false;
}

esp_err_t EnsureWifiReady() {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES ||
        err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        err = nvs_flash_erase();
        if (err == ESP_OK) {
            err = nvs_flash_init();
        }
    }
    if (err != ESP_OK) {
        return err;
    }
    err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

    static bool wifi_initialized = false;
    if (!wifi_initialized) {
        wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
        err = esp_wifi_init(&config);
        if (err != ESP_OK) {
            return err;
        }
        wifi_initialized = true;
    }
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err == ESP_OK) {
        err = esp_wifi_start();
    }
    return err == ESP_ERR_WIFI_CONN ? ESP_OK : err;
}

}  // namespace

const char* ZectrixSelfTest::Name(ZectrixTestId id) {
    switch (id) {
        case ZectrixTestId::kRf: return "WI-FI RF";
        case ZectrixTestId::kAudio: return "AUDIO";
        case ZectrixTestId::kCharge: return "POWER";
        case ZectrixTestId::kButtons: return "BUTTONS";
        default: return "UNKNOWN";
    }
}

ZectrixTestResult ZectrixSelfTest::Run(
    ZectrixTestId id, const UpdateCallback& callback) {
    if (board_ == nullptr) {
        return ZectrixTestResult::kFail;
    }
    board_->DrainButtons();
    switch (id) {
        case ZectrixTestId::kRf: return RunRf(callback);
        case ZectrixTestId::kAudio: return RunAudio(callback);
        case ZectrixTestId::kCharge: return RunCharge(callback);
        case ZectrixTestId::kButtons: return RunButtons(callback);
        default: return ZectrixTestResult::kFail;
    }
}

ZectrixTestResult ZectrixSelfTest::RunRf(const UpdateCallback& callback) {
    auto update = MakeUpdate(ZectrixTestId::kRf, ZectrixTestState::kRunning,
                             "Scanning 2.4 GHz access points...");
    Publish(callback, update);
    const esp_err_t init = EnsureWifiReady();
    if (init != ESP_OK) {
        update.state = ZectrixTestState::kFail;
        SetText(update.hint, sizeof(update.hint), "Wi-Fi init failed");
        SetText(update.details[0].data(), update.details[0].size(), "%s",
                esp_err_to_name(init));
        Publish(callback, update);
        return ZectrixTestResult::kFail;
    }

    const char* target = CONFIG_ZECTRIX_DEMO_RF_TARGET_SSID;
    const bool qualification = target[0] != '\0';
    int consecutive_hits = 0;
    const int64_t deadline = esp_timer_get_time() + kInteractiveTimeoutUs;
    while (esp_timer_get_time() < deadline) {
        wifi_scan_config_t scan = {};
        scan.show_hidden = true;
        scan.scan_type = WIFI_SCAN_TYPE_ACTIVE;
        const esp_err_t scan_result = esp_wifi_scan_start(&scan, true);
        uint16_t count = 0;
        if (scan_result == ESP_OK) {
            esp_wifi_scan_get_ap_num(&count);
        }
        std::vector<wifi_ap_record_t> records(count);
        if (count > 0) {
            esp_wifi_scan_get_ap_records(&count, records.data());
        }

        int best_rssi = -127;
        std::string best_name;
        bool target_found = false;
        for (const auto& record : records) {
            const char* ssid = reinterpret_cast<const char*>(record.ssid);
            if (record.rssi > best_rssi) {
                best_rssi = record.rssi;
                best_name = ssid;
            }
            if (qualification && std::strcmp(ssid, target) == 0) {
                target_found = true;
                best_rssi = record.rssi;
                best_name = ssid;
                break;
            }
        }

        const bool hit = qualification
                             ? target_found &&
                                   best_rssi >= CONFIG_ZECTRIX_DEMO_RF_THRESHOLD_DBM
                             : count > 0;
        consecutive_hits = hit ? consecutive_hits + 1 : 0;
        SetText(update.details[0].data(), update.details[0].size(),
                "MODE: %s", qualification ? "QUALIFICATION" : "GENERIC SCAN");
        SetText(update.details[1].data(), update.details[1].size(),
                "AP COUNT: %u", static_cast<unsigned>(count));
        SetText(update.details[2].data(), update.details[2].size(),
                "BEST: %s", best_name.empty() ? "NOT FOUND" : best_name.c_str());
        SetText(update.details[3].data(), update.details[3].size(),
                "RSSI: %d dBm   HITS: %d/%d", best_rssi, consecutive_hits,
                qualification ? kRfRequiredHits : 1);
        Publish(callback, update);

        if ((!qualification && hit) ||
            consecutive_hits >= kRfRequiredHits) {
            esp_wifi_stop();
            update.state = ZectrixTestState::kPass;
            SetText(update.hint, sizeof(update.hint), "Wi-Fi radio is operational");
            Publish(callback, update);
            return ZectrixTestResult::kPass;
        }
        ZectrixTestResult control;
        if (IsCancelOrShutdown(board_, pdMS_TO_TICKS(250), &control)) {
            esp_wifi_stop();
            return control;
        }
    }
    esp_wifi_stop();
    update.state = ZectrixTestState::kFail;
    SetText(update.hint, sizeof(update.hint), "RF test timed out");
    Publish(callback, update);
    return ZectrixTestResult::kFail;
}

ZectrixTestResult ZectrixSelfTest::RunAudio(const UpdateCallback& callback) {
    auto update = MakeUpdate(ZectrixTestId::kAudio,
                             ZectrixTestState::kRunning,
                             "Playing, recording and decoding AFSK...");
    Publish(callback, update);
    std::array<uint8_t, 6> mac = {};
    esp_read_mac(mac.data(), ESP_MAC_WIFI_STA);
    AudioCodec* codec = board_->PrepareAudio();
    const AcousticSelftestSummary summary = AcousticSelftest().Run(codec, mac);
    update.state = summary.pass ? ZectrixTestState::kPass
                                : ZectrixTestState::kFail;
    SetText(update.hint, sizeof(update.hint), "%s",
            summary.pass ? "Speaker and microphone loopback passed"
                         : "Audio loopback failed");
    SetText(update.details[0].data(), update.details[0].size(),
            "RESULT: %s", summary.pass ? "PASS" : "FAIL");
    SetText(update.details[1].data(), update.details[1].size(),
            "ROUND: %d", summary.round);
    SetText(update.details[2].data(), update.details[2].size(),
            "CENTER FREQUENCY: %d Hz", summary.fc);
    SetText(update.details[3].data(), update.details[3].size(),
            "REASON: %s", AcousticSelftest::FailureReasonToString(summary.reason));
    Publish(callback, update);
    return summary.pass ? ZectrixTestResult::kPass
                        : ZectrixTestResult::kFail;
}

ZectrixTestResult ZectrixSelfTest::RunCharge(const UpdateCallback& callback) {
    auto update = MakeUpdate(ZectrixTestId::kCharge,
                             ZectrixTestState::kRunning,
                 "Checking battery ADC on GPIO3...");
    const int64_t deadline = esp_timer_get_time() + kInteractiveTimeoutUs;
    while (esp_timer_get_time() < deadline) {
        const ZectrixPowerSnapshot power = board_->ReadPowerSnapshot();
        SetText(update.details[0].data(), update.details[0].size(),
        "ADC: %s", power.battery_valid ? "VALID" : "UNAVAILABLE");
        SetText(update.details[1].data(), update.details[1].size(),
        "VOLTAGE: %u mV", power.battery_mv);
        SetText(update.details[2].data(), update.details[2].size(),
        "BATTERY: %u%%", power.battery_percent);
        SetText(update.details[3].data(), update.details[3].size(),
        "CHARGER STATUS: NOT FITTED");
        Publish(callback, update);
    if (power.battery_valid && power.battery_mv > 2500) {
            update.state = ZectrixTestState::kPass;
        SetText(update.hint, sizeof(update.hint), "Battery ADC passed");
            Publish(callback, update);
            return ZectrixTestResult::kPass;
        }
        ZectrixTestResult control;
        if (IsCancelOrShutdown(board_, pdMS_TO_TICKS(300), &control)) {
            return control;
        }
    }
    update.state = ZectrixTestState::kFail;
    SetText(update.hint, sizeof(update.hint), "Battery ADC was not detected");
    Publish(callback, update);
    return ZectrixTestResult::kFail;
}

ZectrixTestResult ZectrixSelfTest::RunButtons(const UpdateCallback& callback) {
    auto update = MakeUpdate(ZectrixTestId::kButtons,
                             ZectrixTestState::kRunning,
                             "Press the requested buttons in order");
    // The key set is board dependent: BOOT / USER on NM-EPD-420-BW and
    // UP / DOWN / AI on RockBase Paper4. ZectrixBoard owns both the list and
    // the names, so this test needs no board switch of its own.
    const size_t count = ZectrixBoard::ButtonCount();
    size_t stage = 0;
    const int64_t deadline = esp_timer_get_time() + kInteractiveTimeoutUs;
    while (stage < count && esp_timer_get_time() < deadline) {
        for (size_t i = 0; i < update.details.size(); ++i) {
            if (i < count) {
                SetText(update.details[i].data(), update.details[i].size(),
                        "%s  %s",
                        i < stage ? "PASS" : (i == stage ? ">>" : "--"),
                        ZectrixBoard::ButtonName(i));
            } else {
                // Blank the slots this board does not use instead of leaving
                // text from the previous test on screen.
                SetText(update.details[i].data(), update.details[i].size(),
                        "%s", "");
            }
        }
        Publish(callback, update);
        ZectrixButtonEvent event;
        if (!board_->WaitButton(&event, pdMS_TO_TICKS(200))) {
            continue;
        }
        if (ZectrixBoard::IsShutdown(event)) {
            return ZectrixTestResult::kShutdown;
        }
        if (ZectrixBoard::IsBack(event)) {
            return ZectrixTestResult::kCancelled;
        }
        const bool confirm = ZectrixBoard::IsConfirm(event);
        if (!confirm && !ZectrixBoard::IsClick(event)) {
            continue;
        }
        // On Paper4 the confirm key also answers to a long press, so compare
        // against the key the stage expects rather than the raw action.
        const ZectrixButton expected = ZectrixBoard::ButtonAt(stage);
        const bool matched = confirm ? expected == ZectrixButton::kOk
                                     : event.button == expected;
        if (matched) {
            ++stage;
        } else {
            stage = 0;
            SetText(update.hint, sizeof(update.hint),
                    "Wrong order - sequence restarted");
        }
    }
    update.state = stage == count ? ZectrixTestState::kPass
                                  : ZectrixTestState::kFail;
    SetText(update.hint, sizeof(update.hint), "%s",
            stage == count ? "All buttons passed" : "Button test timed out");
    Publish(callback, update);
    return stage == count ? ZectrixTestResult::kPass
                          : ZectrixTestResult::kFail;
}

