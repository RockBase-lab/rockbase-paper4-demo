#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>

#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "zectrix_board.h"
#include "zectrix_board_config.h"
#include "zectrix_demo_ui.h"
#include "zectrix_epd.h"
#include "zectrix_epd_frame.h"
#if ZECTRIX_EPD_GRAY4_ENABLED
#include "zectrix_gray4_test.h"
#endif
#include "zectrix_self_test.h"
#include "zectrix_ui_hints.h"

extern "C" {
extern const uint8_t kLighthouse1bppStart[]
    asm("_binary_lighthouse_400x300_1bpp_bin_start");
extern const uint8_t kLighthouse1bppEnd[]
    asm("_binary_lighthouse_400x300_1bpp_bin_end");
extern const uint8_t kSnowPath1bppStart[]
    asm("_binary_snow_path_400x300_1bpp_bin_start");
extern const uint8_t kSnowPath1bppEnd[]
    asm("_binary_snow_path_400x300_1bpp_bin_end");
extern const uint8_t kFootprintAnimationStart[]
    asm("_binary_footprint_animation_bin_start");
extern const uint8_t kFootprintAnimationEnd[]
    asm("_binary_footprint_animation_bin_end");
extern const uint8_t kRockBaseAnimationStart[]
    asm("_binary_rockbase_demo_bin_start");
extern const uint8_t kRockBaseAnimationEnd[]
    asm("_binary_rockbase_demo_bin_end");
}

namespace {

constexpr char kTag[] = "epd_showcase";
constexpr uint8_t kFootprintMagic[] = {'Z', 'F', 'P', '1'};
constexpr size_t kAnimationHeaderSize = 8;
constexpr size_t kStepHeaderSize = 12;
constexpr TickType_t kHomeIdleTimeout = pdMS_TO_TICKS(15000);
constexpr uint8_t kRockBaseMagic[] = {'Z', 'R', 'B', '1'};
constexpr size_t kRockBaseHeaderSize = 12;
constexpr size_t kRockBaseFrameSize = 2 + ZECTRIX_EPD_1BPP_FRAME_BYTES;
#if ZECTRIX_EPD_UC8176_ENABLED
constexpr zectrix_epd_partial_profile_t kRockBaseDefaultProfile = ZECTRIX_EPD_PARTIAL_STREAM;
#if defined(CONFIG_ZECTRIX_EPD_WINDOW_EXPERIMENT)
constexpr size_t kDisplaySceneCount = 5;
#else
constexpr size_t kDisplaySceneCount = 4;
#endif
#else
constexpr zectrix_epd_partial_profile_t kRockBaseDefaultProfile = ZECTRIX_EPD_PARTIAL_BASELINE;
constexpr size_t kDisplaySceneCount = 3;
#endif
constexpr uint16_t kRockBasePartialRefreshLimit = 16;

enum class ControlResult {
    kContinue,
    kSelected,
    kBack,
    kShutdown,
};

struct SceneResult {
    esp_err_t error = ESP_OK;
    int64_t elapsed_ms = 0;
    ControlResult control = ControlResult::kContinue;
};

uint16_t ReadLe16(const uint8_t* data) {
    return static_cast<uint16_t>(data[0]) |
           static_cast<uint16_t>(data[1] << 8);
}

class DemoApp {
public:
    DemoApp() : ui_(nullptr), tests_(&board_) {
        test_states_.fill(ZectrixTestState::kWait);
    }

    void Run() {
        const esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
        if (cause == ESP_SLEEP_WAKEUP_EXT1) {
            ESP_LOGI(kTag, "woken from deep sleep by ext1, pads 0x%llx",
                     static_cast<unsigned long long>(
                         esp_sleep_get_ext1_wakeup_status()));
        } else if (cause != ESP_SLEEP_WAKEUP_UNDEFINED) {
            ESP_LOGI(kTag, "woken from deep sleep, cause %d",
                     static_cast<int>(cause));
        }

        esp_err_t err = board_.Init();
        if (err != ESP_OK) {
            ESP_LOGE(kTag, "board initialization failed: %s", esp_err_to_name(err));
        }

        zectrix_epd_config_t config = {};
#if ZECTRIX_EPD_UC8176_ENABLED
        // KEGM042001M05 / SE8340 panel: UC8176-V2 command set.
        zectrix_epd_get_config(ZECTRIX_EPD_CONTROLLER_UC8176, &config);
#else
        // GYE042A87 / SSD1683, the panel both boards ship with.
        zectrix_epd_get_config(ZECTRIX_EPD_CONTROLLER_SSD1683, &config);
#endif
        // The panel FPC is identical on both boards, but the pin map belongs to
        // the board component: Paper4 v1.1 moved RST from GPIO5 to GPIO43.
        config.pin_sclk = ZECTRIX_EPD_PIN_SCLK;
        config.pin_mosi = ZECTRIX_EPD_PIN_MOSI;
        config.pin_cs = ZECTRIX_EPD_PIN_CS;
        config.pin_dc = ZECTRIX_EPD_PIN_DC;
        config.pin_reset = ZECTRIX_EPD_PIN_RST;
        config.pin_busy = ZECTRIX_EPD_PIN_BUSY;
        err = zectrix_epd_new(&config, &epd_);
        if (err != ESP_OK) {
            ESP_LOGE(kTag, "EPD initialization failed: %s", esp_err_to_name(err));
            return;
        }
        ui_.SetEpd(epd_);
        ESP_ERROR_CHECK(ui_.ShowSplash());
        Wait(pdMS_TO_TICKS(1500), false);

#if defined(CONFIG_ZECTRIX_EPD_REFRESH_BENCH_AUTORUN)
        ESP_LOGI(kTag, "RockBase benchmark begin");
        for (auto profile : {ZECTRIX_EPD_PARTIAL_BASELINE,
                             ZECTRIX_EPD_PARTIAL_STREAM,
#if defined(CONFIG_ZECTRIX_EPD_WINDOW_EXPERIMENT)
                             ZECTRIX_EPD_PARTIAL_WINDOW,
#endif
                             }) {
            const SceneResult bench = RunRockBase(profile);
            if (bench.control == ControlResult::kShutdown) Shutdown();
            if (bench.error != ESP_OK || bench.control != ControlResult::kContinue) {
                ESP_LOGE(kTag, "RockBase benchmark aborted: %s", esp_err_to_name(bench.error));
                break;
            }
        }
        ESP_LOGI(kTag, "RockBase benchmark end");
#endif
        while (true) {
            const ControlResult result = RunHome();
            if (result == ControlResult::kShutdown) {
                Shutdown();
            }
        }
    }

private:
    ControlResult Wait(TickType_t duration, bool any_click_returns) {
        const TickType_t start = xTaskGetTickCount();
        while (xTaskGetTickCount() - start < duration) {
            ZectrixButtonEvent event;
            const TickType_t elapsed = xTaskGetTickCount() - start;
            const TickType_t remaining = duration > elapsed ? duration - elapsed : 0;
            if (!board_.WaitButton(&event,
                                   std::min(remaining, pdMS_TO_TICKS(100)))) {
                continue;
            }
            if (ZectrixBoard::IsShutdown(event)) {
                return ControlResult::kShutdown;
            }
            if (ZectrixBoard::IsBack(event)) {
                return ControlResult::kBack;
            }
            if (any_click_returns &&
                (ZectrixBoard::IsClick(event) ||
                 ZectrixBoard::IsConfirm(event))) {
                return ControlResult::kBack;
            }
        }
        return ControlResult::kContinue;
    }

    ControlResult RunMenu(const char* title, const char* const* items,
                          size_t count, const char* footer,
                          size_t* selected, TickType_t idle_timeout = portMAX_DELAY) {
        ESP_ERROR_CHECK(ui_.ShowMenu(title, items, count, *selected, footer, true));
        while (true) {
            ZectrixButtonEvent event;
            if (!board_.WaitButton(&event, idle_timeout)) {
                return ControlResult::kContinue;
            }
            if (ZectrixBoard::IsShutdown(event)) {
                return ControlResult::kShutdown;
            }
            if (ZectrixBoard::IsBack(event)) {
                return ControlResult::kBack;
            }
            if (ZectrixBoard::IsConfirm(event)) {
                return ControlResult::kSelected;
            }
            if (!ZectrixBoard::IsClick(event)) {
                continue;
            }
            if (event.button == ZectrixButton::kUp) {
                *selected = (*selected + count - 1) % count;
                ESP_ERROR_CHECK(ui_.ShowMenu(title, items, count, *selected,
                                             footer, false));
            } else if (event.button == ZectrixButton::kDown) {
                *selected = (*selected + 1) % count;
                ESP_ERROR_CHECK(ui_.ShowMenu(title, items, count, *selected,
                                             footer, false));
            }
        }
    }

    ControlResult RunHome() {
        // The 4-level lab is compiled only into a 4-level panel build, so the
        // menu and its dispatch share the switch with the driver support.
        enum HomeItem : size_t {
            kAutoShowcase = 0,
            kDisplayGallery,
#if ZECTRIX_EPD_GRAY4_ENABLED
            kGray4Lab,
#endif
            kHardwareTests,
            kDeviceInfo,
            kAbout,
            kHomeItemCount,
        };
        static constexpr const char* kItems[kHomeItemCount] = {
            "AUTO SHOWCASE",
            "DISPLAY GALLERY",
#if ZECTRIX_EPD_GRAY4_ENABLED
            "4-GRAY LAB",
#endif
            "HARDWARE TESTS",
            "DEVICE INFO",
            "ABOUT & LICENSE"};
        size_t selected = 0;
        while (true) {
            const ControlResult menu = RunMenu(
                "ZECTRIX | HARDWARE SHOWCASE", kItems,
                static_cast<size_t>(kHomeItemCount),
                ZECTRIX_HINT_HOME, &selected,
                kHomeIdleTimeout);
            if (menu == ControlResult::kShutdown) {
                return menu;
            }
            if (menu == ControlResult::kBack) {
                continue;
            }
            if (menu == ControlResult::kContinue) {
                selected = 0;
            }
            // A timeout and selecting AUTO SHOWCASE intentionally share the
            // same first action.
            ControlResult result = ControlResult::kContinue;
            switch (static_cast<HomeItem>(selected)) {
                case kAutoShowcase:
                    result = RunAutoShowcase();
                    break;
                case kDisplayGallery:
                    result = RunDisplayGallery();
                    break;
#if ZECTRIX_EPD_GRAY4_ENABLED
                case kGray4Lab:
                    result = RunGray4Lab();
                    break;
#endif
                case kHardwareTests:
                    result = RunHardwareTests();
                    break;
                case kDeviceInfo:
                    result = RunDeviceInfo();
                    break;
                case kAbout:
                    ESP_ERROR_CHECK(ui_.ShowAbout());
                    result = Wait(portMAX_DELAY, false);
                    break;
                default:
                    break;
            }
            if (result == ControlResult::kShutdown) return result;
        }
    }

    SceneResult RunLighthouse() {
        SceneResult result;
        const size_t size = static_cast<size_t>(kLighthouse1bppEnd -
                                                kLighthouse1bppStart);
        if (size != ZECTRIX_EPD_1BPP_FRAME_BYTES) {
            result.error = ESP_ERR_INVALID_SIZE;
            return result;
        }
        const int64_t start = esp_timer_get_time();
        result.error = zectrix_epd_power_on(epd_);
        if (result.error == ESP_OK) {
            result.error = zectrix_epd_refresh_full_1bpp(
                epd_, kLighthouse1bppStart, size);
        }
        zectrix_epd_power_off(epd_);
        result.elapsed_ms = (esp_timer_get_time() - start) / 1000;
        if (result.error == ESP_OK) {
            result.control = Wait(pdMS_TO_TICKS(2500), true);
        }
        return result;
    }

    SceneResult RunFootprints() {
        SceneResult result;
        const size_t background_size = static_cast<size_t>(
            kSnowPath1bppEnd - kSnowPath1bppStart);
        const size_t animation_size = static_cast<size_t>(
            kFootprintAnimationEnd - kFootprintAnimationStart);
        if (background_size != ZECTRIX_EPD_1BPP_FRAME_BYTES ||
            animation_size < kAnimationHeaderSize ||
            std::memcmp(kFootprintAnimationStart, kFootprintMagic,
                        sizeof(kFootprintMagic)) != 0) {
            result.error = ESP_ERR_INVALID_SIZE;
            return result;
        }

        const int64_t start = esp_timer_get_time();
        result.error = zectrix_epd_power_on(epd_);
        if (result.error == ESP_OK) {
            result.error = zectrix_epd_refresh_full_1bpp(
                epd_, kSnowPath1bppStart, background_size);
        }
        if (result.error == ESP_OK) {
            result.control = Wait(pdMS_TO_TICKS(900), true);
        }

        const uint16_t count = ReadLe16(kFootprintAnimationStart + 4);
        const uint8_t* cursor = kFootprintAnimationStart + kAnimationHeaderSize;
        for (uint16_t index = 0;
             result.error == ESP_OK &&
             result.control == ControlResult::kContinue && index < count;
             ++index) {
            if (static_cast<size_t>(kFootprintAnimationEnd - cursor) <
                kStepHeaderSize) {
                result.error = ESP_ERR_INVALID_SIZE;
                break;
            }
            const uint16_t x = ReadLe16(cursor);
            const uint16_t y = ReadLe16(cursor + 2);
            const uint16_t width = ReadLe16(cursor + 4);
            const uint16_t height = ReadLe16(cursor + 6);
            const uint16_t data_size = ReadLe16(cursor + 10);
            cursor += kStepHeaderSize;
            const size_t expected = static_cast<size_t>((width + 7) / 8) * height;
            if (data_size != expected ||
                data_size > static_cast<size_t>(kFootprintAnimationEnd - cursor)) {
                result.error = ESP_ERR_INVALID_SIZE;
                break;
            }
            const zectrix_epd_rect_t rect = {
                static_cast<int>(x), static_cast<int>(y),
                static_cast<int>(width), static_cast<int>(height)};
            result.error = zectrix_epd_refresh_partial_1bpp(
                epd_, &rect, cursor, data_size);
            cursor += data_size;
            if (result.error == ESP_OK) {
                result.control = Wait(pdMS_TO_TICKS(400), true);
            }
        }
        zectrix_epd_power_off(epd_);
        result.elapsed_ms = (esp_timer_get_time() - start) / 1000;
        if (result.error == ESP_OK &&
            result.control == ControlResult::kContinue) {
            result.control = Wait(pdMS_TO_TICKS(2200), true);
        }
        return result;
    }

    SceneResult RunRockBase(zectrix_epd_partial_profile_t profile =
                                 kRockBaseDefaultProfile) {
        SceneResult result;
        const size_t size = static_cast<size_t>(
            kRockBaseAnimationEnd - kRockBaseAnimationStart);
        if (size < kRockBaseHeaderSize ||
            std::memcmp(kRockBaseAnimationStart, kRockBaseMagic,
                        sizeof(kRockBaseMagic)) != 0 ||
            ReadLe16(kRockBaseAnimationStart + 4) != ZECTRIX_EPD_PANEL_WIDTH ||
            ReadLe16(kRockBaseAnimationStart + 6) != ZECTRIX_EPD_PANEL_HEIGHT ||
            ReadLe16(kRockBaseAnimationStart + 10) != 0) {
            result.error = ESP_ERR_INVALID_SIZE;
            return result;
        }
        const uint16_t count = ReadLe16(kRockBaseAnimationStart + 8);
        if (count == 0 || size != kRockBaseHeaderSize + count * kRockBaseFrameSize) {
            result.error = ESP_ERR_INVALID_SIZE;
            return result;
        }
        for (uint16_t index = 0; index < count; ++index) {
            if (ReadLe16(kRockBaseAnimationStart + kRockBaseHeaderSize +
                         index * kRockBaseFrameSize) == 0) {
                result.error = ESP_ERR_INVALID_ARG;
                return result;
            }
        }

        const bool experimental = profile != ZECTRIX_EPD_PARTIAL_BASELINE;
        const char* profile_name = profile == ZECTRIX_EPD_PARTIAL_WINDOW
            ? "window" : (experimental ? "stream" : "baseline");
        uint8_t* packed = nullptr;
        if (profile == ZECTRIX_EPD_PARTIAL_WINDOW) {
            packed = static_cast<uint8_t*>(heap_caps_malloc(
                ZECTRIX_EPD_1BPP_FRAME_BYTES, MALLOC_CAP_8BIT));
            if (packed == nullptr) { result.error = ESP_ERR_NO_MEM; return result; }
        }
        const int64_t start = esp_timer_get_time();
        result.error = zectrix_epd_set_partial_profile(epd_, profile);
#if ZECTRIX_EPD_UC8176_ENABLED
        if (result.error == ESP_OK) result.error = zectrix_epd_set_partial_refresh_limit(
            epd_, kRockBasePartialRefreshLimit);
#endif
        if (result.error == ESP_OK) result.error = zectrix_epd_power_on(epd_);
        size_t partial_count = 0;
        const uint8_t* previous = nullptr;
        for (uint16_t index = 0;
             index < count && result.error == ESP_OK &&
             result.control == ControlResult::kContinue; ++index) {
            const uint8_t* frame = kRockBaseAnimationStart +
                kRockBaseHeaderSize + index * kRockBaseFrameSize;
            const uint16_t duration_ms = ReadLe16(frame);
            const uint16_t target_ms = experimental && index + 1 < count
                ? std::min<uint16_t>(duration_ms, 400) : duration_ms;
            const uint8_t* pixels = frame + 2;
            const int64_t frame_start = esp_timer_get_time();
            const auto delta = previous == nullptr ? zectrix_epd_frame::Delta{}
                : zectrix_epd_frame::FindDelta(previous, pixels,
                    ZECTRIX_EPD_PANEL_WIDTH, ZECTRIX_EPD_PANEL_HEIGHT);
            const bool skip = experimental && previous != nullptr && delta.changed_pixels == 0;
            const bool full = !skip && (index == 0 ||
                (ZECTRIX_EPD_UC8176_ENABLED &&
                 partial_count >= kRockBasePartialRefreshLimit));
            zectrix_epd_rect_t rect = {
                0, 0, ZECTRIX_EPD_PANEL_WIDTH, ZECTRIX_EPD_PANEL_HEIGHT};
            if (skip) {
                // Retain the source frame's duration without driving unchanged pixels.
            } else if (full) {
                result.error = zectrix_epd_refresh_full_1bpp(
                    epd_, pixels, ZECTRIX_EPD_1BPP_FRAME_BYTES);
                partial_count = 0;
            } else {
                const uint8_t* payload = pixels;
                size_t payload_size = ZECTRIX_EPD_1BPP_FRAME_BYTES;
                if (packed != nullptr) {
                    rect = {delta.x, delta.y, delta.width, delta.height};
                    zectrix_epd_frame::CopyWindow(pixels, ZECTRIX_EPD_PANEL_WIDTH,
                                                  delta, packed);
                    payload = packed;
                    payload_size = static_cast<size_t>(rect.width / 8) * rect.height;
                }
                result.error = zectrix_epd_refresh_partial_1bpp(
                    epd_, &rect, payload, payload_size);
                if (result.error == ESP_OK) ++partial_count;
            }
            zectrix_epd_refresh_stats_t stats = {};
            if (!skip) zectrix_epd_get_refresh_stats(epd_, &stats);
            // Preparation, extraction and logging count toward the target interval.
            ESP_LOGI(kTag,
                "RockBase profile=%s frame=%u/%u type=%s total_us=%lld "
                "setup_us=%lld old_us=%lld merge_us=%lld new_us=%lld waveform_us=%lld "
                "bytes=%u x=%d y=%d w=%d h=%d flips=%u b2w=%u w2b=%u target_ms=%u error=%s",
                profile_name, static_cast<unsigned>(index + 1), static_cast<unsigned>(count),
                skip ? "SKIP" : (stats.full ? "FULL" : "PARTIAL"),
                static_cast<long long>(stats.total_us), static_cast<long long>(stats.setup_us),
                static_cast<long long>(stats.old_ram_us), static_cast<long long>(stats.merge_us),
                static_cast<long long>(stats.new_ram_us), static_cast<long long>(stats.waveform_us),
                static_cast<unsigned>(stats.ram_bytes), stats.window.x, stats.window.y,
                stats.window.width, stats.window.height, static_cast<unsigned>(delta.changed_pixels),
                static_cast<unsigned>(delta.black_to_white), static_cast<unsigned>(delta.white_to_black),
                static_cast<unsigned>(target_ms), esp_err_to_name(result.error));
            if (result.error == ESP_OK) {
                previous = pixels;
                const int64_t work_ms = (esp_timer_get_time() - frame_start) / 1000;
                const int64_t remaining_ms = index + 1 == count ? duration_ms
                    : std::max<int64_t>(0, target_ms - work_ms);
                result.control = Wait(std::max<TickType_t>(
                    1, pdMS_TO_TICKS(remaining_ms)), true);
            }
        }
        const esp_err_t off = zectrix_epd_power_off(epd_);
        if (result.error == ESP_OK) result.error = off;
        const esp_err_t profile_restore = zectrix_epd_set_partial_profile(
            epd_, ZECTRIX_EPD_PARTIAL_BASELINE);
        if (result.error == ESP_OK) result.error = profile_restore;
#if ZECTRIX_EPD_UC8176_ENABLED
        const esp_err_t restored = zectrix_epd_set_partial_refresh_limit(epd_, 0);
        if (result.error == ESP_OK) result.error = restored;
#endif
        heap_caps_free(packed);
        result.elapsed_ms = (esp_timer_get_time() - start) / 1000;
        return result;
    }

    SceneResult RunScene(size_t scene) {
        ESP_LOGI(kTag, "running display scene %u", static_cast<unsigned>(scene));
        if (scene == 0) return RunLighthouse();
        if (scene == 2) return RunRockBase();
#if ZECTRIX_EPD_UC8176_ENABLED
        if (scene == 3) return RunRockBase(ZECTRIX_EPD_PARTIAL_BASELINE);
#if defined(CONFIG_ZECTRIX_EPD_WINDOW_EXPERIMENT)
        if (scene == 4) return RunRockBase(ZECTRIX_EPD_PARTIAL_WINDOW);
#endif
#endif
        return RunFootprints();
    }

    ControlResult RunAutoShowcase() {
        while (true) {
            for (size_t scene = 0; scene < 2; ++scene) {
                const SceneResult result = RunScene(scene);
                if (result.error != ESP_OK) {
                    ESP_LOGE(kTag, "scene failed: %s",
                             esp_err_to_name(result.error));
                    return ControlResult::kBack;
                }
                if (result.control != ControlResult::kContinue) {
                    return result.control;
                }
            }
        }
    }

    ControlResult RunDisplayGallery() {
        static constexpr const char* kItems[] = {
            "FULL REFRESH / 1BPP", "PARTIAL / FOOTPRINTS",
#if ZECTRIX_EPD_UC8176_ENABLED
            "ROCKBASE DEMO / STREAM", "ROCKBASE / BASELINE TEST",
#if defined(CONFIG_ZECTRIX_EPD_WINDOW_EXPERIMENT)
            "ROCKBASE / WINDOW TEST",
#endif
#else
            "ROCKBASE DEMO / PARTIAL",
#endif
            "RUN ALL SCENES"};
        static constexpr const char* kTitles[] = {
            "LIGHTHOUSE", "FOOTPRINTS", "ROCKBASE DEMO",
#if ZECTRIX_EPD_UC8176_ENABLED
            "ROCKBASE BASELINE",
#if defined(CONFIG_ZECTRIX_EPD_WINDOW_EXPERIMENT)
            "ROCKBASE WINDOW",
#endif
#endif
        };
        static constexpr const char* kModes[] = {
            "FULL", "PARTIAL",
#if ZECTRIX_EPD_UC8176_ENABLED
            "STREAM", "PARTIAL",
#if defined(CONFIG_ZECTRIX_EPD_WINDOW_EXPERIMENT)
            "WINDOW",
#endif
#else
            "PARTIAL",
#endif
        };
        static constexpr const char* kFormats[] = {
            "1BPP B/W", "1BPP B/W", "1BPP B/W",
#if ZECTRIX_EPD_UC8176_ENABLED
            "1BPP B/W",
#if defined(CONFIG_ZECTRIX_EPD_WINDOW_EXPERIMENT)
            "1BPP B/W",
#endif
#endif
        };
        static_assert(std::size(kItems) == kDisplaySceneCount + 1);
        static_assert(std::size(kTitles) == kDisplaySceneCount);
        static_assert(std::size(kModes) == kDisplaySceneCount);
        static_assert(std::size(kFormats) == kDisplaySceneCount);
        size_t selected = 0;
        while (true) {
            const ControlResult menu = RunMenu(
                "DISPLAY GALLERY", kItems, std::size(kItems),
                ZECTRIX_HINT_RUN, &selected);
            if (menu == ControlResult::kShutdown) return menu;
            if (menu == ControlResult::kBack) {
                return ControlResult::kBack;
            }
            if (selected == kDisplaySceneCount) {
                for (size_t scene = 0; scene < kDisplaySceneCount; ++scene) {
                    const SceneResult result = RunScene(scene);
                    if (result.control == ControlResult::kShutdown) return result.control;
                    if (result.control == ControlResult::kBack) break;
                }
                continue;
            }
            const SceneResult result = RunScene(selected);
            if (result.control == ControlResult::kShutdown) return result.control;
            if (selected >= 2 && result.control == ControlResult::kBack) continue;
            ESP_ERROR_CHECK(ui_.ShowSceneInfo(
                kTitles[selected], kModes[selected], kFormats[selected],
                ZECTRIX_EPD_1BPP_FRAME_BYTES,
                result.elapsed_ms, result.error));
            while (true) {
                ZectrixButtonEvent event;
                if (!board_.WaitButton(&event, portMAX_DELAY)) continue;
                if (ZectrixBoard::IsShutdown(event)) {
                    return ControlResult::kShutdown;
                }
                if (ZectrixBoard::IsConfirm(event) ||
                    ZectrixBoard::IsBack(event)) {
                    break;
                }
            }
        }
    }

#if ZECTRIX_EPD_GRAY4_ENABLED

    // Show one 4-level test scene. The image stays on the panel while we
    // wait, so the timing printout goes to the console instead of the screen.
    ControlResult RunGray4Scene(size_t index, TickType_t hold) {
        int64_t elapsed_ms = 0;
        const esp_err_t err = zectrix_gray4_render(
            epd_, static_cast<zectrix_gray4_scene_t>(index), &elapsed_ms);
        ESP_LOGI(kTag, "4-level scene %s finished in %lld ms: %s",
                 zectrix_gray4_scene_name(
                     static_cast<zectrix_gray4_scene_t>(index)),
                 static_cast<long long>(elapsed_ms), esp_err_to_name(err));
        if (err != ESP_OK) {
            // Leave a readable message on the 1bpp UI path instead of a stale
            // half-drawn 4-level frame.
            ESP_ERROR_CHECK(ui_.ShowSceneInfo(
                zectrix_gray4_scene_name(
                    static_cast<zectrix_gray4_scene_t>(index)),
                "FULL / 4-LEVEL", "2BPP GRAY4",
                ZECTRIX_EPD_4GRAY_FRAME_BYTES, elapsed_ms, err));
            return Wait(pdMS_TO_TICKS(2500), true);
        }
        return Wait(hold, true);
    }

    ControlResult RunGray4Lab() {
        constexpr size_t kSceneCount =
            static_cast<size_t>(ZECTRIX_GRAY4_SCENE_COUNT);
        static constexpr const char* kItems[] = {
            "ALIGNMENT", "LEVEL BARS", "RAMP + DITHER", "TEXT", "GHOSTING",
            "RUN ALL"};
        size_t selected = 0;
        while (true) {
            const ControlResult menu = RunMenu(
                "4-GRAY LAB (2BPP)", kItems, std::size(kItems),
                ZECTRIX_HINT_RUN, &selected);
            if (menu == ControlResult::kShutdown) return menu;
            if (menu == ControlResult::kBack) return menu;
            if (selected == kSceneCount) {
                // Back-to-back scenes: the previous image is the best check
                // for residue on the new waveform.
                for (size_t scene = 0; scene < kSceneCount; ++scene) {
                    const ControlResult result =
                        RunGray4Scene(scene, pdMS_TO_TICKS(2500));
                    if (result == ControlResult::kShutdown) return result;
                    if (result == ControlResult::kBack) break;
                }
                continue;
            }
            const ControlResult result = RunGray4Scene(selected, portMAX_DELAY);
            if (result == ControlResult::kShutdown) return result;
        }
    }

#endif  // ZECTRIX_EPD_GRAY4_ENABLED

    ControlResult RunHardwareTests() {
        static constexpr const char* kItems[] = {
            "RUN ALL TESTS", "SELECT INDIVIDUAL TEST"};
        size_t selected = 0;
        const ControlResult menu = RunMenu(
            "HARDWARE TESTS", kItems, std::size(kItems),
            ZECTRIX_HINT_SELECT, &selected);
        if (menu == ControlResult::kShutdown) return menu;
        if (menu == ControlResult::kBack) return menu;
        return selected == 0 ? RunAllTests() : RunIndividualTests();
    }

    ZectrixTestResult ExecuteTest(ZectrixTestId id) {
        test_states_[static_cast<size_t>(id)] = ZectrixTestState::kRunning;
        return tests_.Run(id, [this](const ZectrixTestUpdate& update) {
            test_states_[static_cast<size_t>(update.id)] = update.state;
            const esp_err_t err = ui_.ShowTestUpdate(update, test_states_);
            if (err != ESP_OK) {
                ESP_LOGE(kTag, "test UI refresh failed: %s", esp_err_to_name(err));
            }
        });
    }

    ControlResult RunAllTests() {
        test_states_.fill(ZectrixTestState::kWait);
        for (size_t i = 0; i < static_cast<size_t>(ZectrixTestId::kCount); ++i) {
            const ZectrixTestId id = static_cast<ZectrixTestId>(i);
            ESP_ERROR_CHECK(ui_.ShowTestMenu(i, test_states_, true));
            const ZectrixTestResult result = ExecuteTest(id);
            if (result == ZectrixTestResult::kShutdown) {
                return ControlResult::kShutdown;
            }
            if (result == ZectrixTestResult::kCancelled) {
                break;
            }
            test_states_[i] = result == ZectrixTestResult::kPass
                                  ? ZectrixTestState::kPass
                                  : ZectrixTestState::kFail;
            const ControlResult pause = Wait(pdMS_TO_TICKS(800), false);
            if (pause == ControlResult::kShutdown) return pause;
        }
        ESP_ERROR_CHECK(ui_.ShowTestSummary(test_states_));
        return Wait(portMAX_DELAY, true);
    }

    ControlResult RunIndividualTests() {
        size_t selected = 0;
        ESP_ERROR_CHECK(ui_.ShowTestMenu(selected, test_states_, true));
        while (true) {
            ZectrixButtonEvent event;
            if (!board_.WaitButton(&event, portMAX_DELAY)) continue;
            if (ZectrixBoard::IsShutdown(event)) {
                return ControlResult::kShutdown;
            }
            if (ZectrixBoard::IsBack(event)) {
                return ControlResult::kBack;
            }
            const bool confirm = ZectrixBoard::IsConfirm(event);
            if (!confirm && !ZectrixBoard::IsClick(event)) continue;
            if (event.button == ZectrixButton::kUp) {
                selected = (selected + 3) % 4;
                ESP_ERROR_CHECK(ui_.ShowTestMenu(selected, test_states_, false));
            } else if (event.button == ZectrixButton::kDown) {
                selected = (selected + 1) % 4;
                ESP_ERROR_CHECK(ui_.ShowTestMenu(selected, test_states_, false));
            } else if (confirm) {
                const ZectrixTestId id = static_cast<ZectrixTestId>(selected);
                const ZectrixTestResult result = ExecuteTest(id);
                if (result == ZectrixTestResult::kShutdown) {
                    return ControlResult::kShutdown;
                }
                test_states_[selected] = result == ZectrixTestResult::kPass
                                             ? ZectrixTestState::kPass
                                             : (result == ZectrixTestResult::kFail
                                                    ? ZectrixTestState::kFail
                                                    : test_states_[selected]);
                const ControlResult pause = Wait(pdMS_TO_TICKS(1200), true);
                if (pause == ControlResult::kShutdown) {
                    return pause;
                }
                ESP_ERROR_CHECK(ui_.ShowTestMenu(selected, test_states_, true));
            }
        }
    }

    ControlResult RunDeviceInfo() {
        uint8_t mac_bytes[6] = {};
        esp_read_mac(mac_bytes, ESP_MAC_WIFI_STA);
        char mac[24];
        std::snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X",
                      mac_bytes[0], mac_bytes[1], mac_bytes[2], mac_bytes[3],
                      mac_bytes[4], mac_bytes[5]);
        uint32_t flash_bytes = 0;
        esp_flash_get_size(nullptr, &flash_bytes);
        const uint32_t psram_bytes = static_cast<uint32_t>(
            heap_caps_get_total_size(MALLOC_CAP_SPIRAM));
        ESP_ERROR_CHECK(ui_.ShowDeviceInfo(
            board_.ReadPowerSnapshot(), mac, flash_bytes / (1024 * 1024),
            psram_bytes / (1024 * 1024)));
        return Wait(portMAX_DELAY, false);
    }

    [[noreturn]] void Shutdown() {
        ESP_LOGI(kTag, "clearing display before shutdown");
        const esp_err_t clear = ui_.ClearDisplay();
        if (clear != ESP_OK) {
            ESP_LOGW(kTag, "display clear failed: %s", esp_err_to_name(clear));
        }
        // The glass keeps the cleared image without the controller's analog
        // stage, so power the panel down before sleeping.
        const esp_err_t off = zectrix_epd_power_off(epd_);
        if (off != ESP_OK) {
            ESP_LOGW(kTag, "panel power off failed: %s", esp_err_to_name(off));
        }
        board_.SetPowerLed(false);
        board_.SetAudioPower(false);
        ESP_LOGI(kTag, "cutting battery latch");
        vTaskDelay(pdMS_TO_TICKS(100));
        board_.CutBatteryPower();
        vTaskDelay(pdMS_TO_TICKS(100));

        // ext1 instead of ext0: ext0 keeps the RTC_PERIPH domain powered for
        // the whole sleep, ext1 does not. The keys are active low.
        const uint64_t wake_mask = board_.PrepareDeepSleep();
#if ZECTRIX_RTC_INT_CAN_WAKE
        ESP_LOGI(kTag, "deep sleep, ext1 wake pads: AI/BOOT + RTC INT");
#else
        ESP_LOGI(kTag, "deep sleep, ext1 wake pads: AI/BOOT");
#endif
        esp_sleep_enable_ext1_wakeup(wake_mask, ESP_EXT1_WAKEUP_ANY_LOW);
        esp_deep_sleep_start();
    }

    ZectrixBoard board_;
    zectrix_epd_handle_t epd_ = nullptr;
    ZectrixDemoUi ui_;
    ZectrixSelfTest tests_;
    std::array<ZectrixTestState,
               static_cast<size_t>(ZectrixTestId::kCount)> test_states_;
};

}  // namespace

extern "C" void app_main(void) {
    static DemoApp app;
    app.Run();
}
