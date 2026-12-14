#include "zectrix_board.h"

#include <algorithm>
#include <array>
#include <new>

#include "audio_codec.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "es8311_audio_codec.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/task.h"
#include "zectrix_board_config.h"

namespace {

constexpr char kTag[] = "zectrix_board";
constexpr TickType_t kButtonPoll = pdMS_TO_TICKS(20);
constexpr TickType_t kButtonDebounce = pdMS_TO_TICKS(40);
constexpr TickType_t kOkLongPress = pdMS_TO_TICKS(1500);
constexpr TickType_t kUpLongPress = pdMS_TO_TICKS(1500);
constexpr TickType_t kDownLongPress = pdMS_TO_TICKS(3000);
constexpr adc_channel_t kBatteryAdcChannel = ADC_CHANNEL_2;

struct ButtonDefinition {
    gpio_num_t gpio;
    ZectrixButton button;
    const char* name;
    // UP/DOWN report on the debounced press edge so scrolling feels instant.
    // A key that also has a long-press action reports on release instead, so a
    // hold can never produce both a click and a long press.
    bool click_on_press;
    // portMAX_DELAY = this key has no long-press action.
    TickType_t long_press;
};

#if defined(CONFIG_ZECTRIX_BOARD_ROCKBASE_PAPER4)
// UP / DOWN / AI. Hold UP 1.5 s returns to the previous menu, hold DOWN 3 s
// powers off, and the AI key confirms on a click and on a long press - the
// board layer only reports the raw event, IsConfirm() decides its meaning.
constexpr std::array<ButtonDefinition, 3> kButtons = {{
    {ZECTRIX_BUTTON_UP, ZectrixButton::kUp, "UP", false, kUpLongPress},
    {ZECTRIX_BUTTON_DOWN, ZectrixButton::kDown, "DOWN", true, kDownLongPress},
    {ZECTRIX_BUTTON_OK, ZectrixButton::kOk, "AI / BOOT", false, kOkLongPress},
}};
#else
constexpr std::array<ButtonDefinition, 2> kButtons = {{
    {ZECTRIX_BUTTON_OK, ZectrixButton::kOk, "BOOT / OK", false, kOkLongPress},
    {ZECTRIX_BUTTON_DOWN, ZectrixButton::kDown, "USER", true, kDownLongPress},
}};
#endif

}  // namespace

extern "C" void BoardI2cForcePowerOn() {
    gpio_hold_dis(ZECTRIX_AUDIO_POWER);
    gpio_set_level(ZECTRIX_AUDIO_POWER, 1);
    gpio_hold_en(ZECTRIX_AUDIO_POWER);
}

ZectrixBoard::ZectrixBoard() = default;

ZectrixBoard::~ZectrixBoard() {
    if (button_task_ != nullptr) {
        vTaskDelete(button_task_);
        button_task_ = nullptr;
    }
    audio_.reset();
    if (i2c_bus_ != nullptr) {
        i2c_del_master_bus(i2c_bus_);
        i2c_bus_ = nullptr;
    }
    if (adc_cali_ != nullptr) {
        adc_cali_delete_scheme_curve_fitting(adc_cali_);
        adc_cali_ = nullptr;
    }
    if (adc_handle_ != nullptr) {
        adc_oneshot_del_unit(adc_handle_);
        adc_handle_ = nullptr;
    }
    if (button_queue_ != nullptr) {
        vQueueDelete(button_queue_);
        button_queue_ = nullptr;
    }
}

esp_err_t ZectrixBoard::InitPowerAndGpio() {
    // A wake from deep sleep keeps every pad latched from the previous
    // session. Release them before the pins are reconfigured, otherwise the
    // rails stay parked off and the keys stay pulled.
    gpio_deep_sleep_hold_dis();
    gpio_hold_dis(ZECTRIX_AUDIO_POWER);
    gpio_hold_dis(ZECTRIX_ADC_POWER);
    gpio_hold_dis(ZECTRIX_EPD_PIN_CS);
    if (ZECTRIX_BUTTON_UP != GPIO_NUM_NC) {
        gpio_hold_dis(ZECTRIX_BUTTON_UP);
    }

    gpio_config_t outputs = {};
    outputs.pin_bit_mask = (1ULL << ZECTRIX_AUDIO_POWER) |
                           (1ULL << ZECTRIX_ADC_POWER);
    outputs.mode = GPIO_MODE_OUTPUT;
    outputs.pull_up_en = GPIO_PULLUP_DISABLE;
    outputs.pull_down_en = GPIO_PULLDOWN_DISABLE;
    outputs.intr_type = GPIO_INTR_DISABLE;
    esp_err_t err = gpio_config(&outputs);
    if (err != ESP_OK) {
        return err;
    }

    SetAudioPower(true);
#if ZECTRIX_ADC_POWER_ALWAYS_ON
    // Paper4: GPIO40 also supplies the I2C pull-ups (and AHT20 / SD / NFC), so
    // it stays high for the whole session instead of being pulsed per reading.
    gpio_set_level(ZECTRIX_ADC_POWER, 1);
#else
    gpio_set_level(ZECTRIX_ADC_POWER, 0);
#endif

    gpio_config_t inputs = {};
    inputs.pin_bit_mask = 0;
    for (const ButtonDefinition& definition : kButtons) {
        if (definition.gpio != GPIO_NUM_NC) {
            inputs.pin_bit_mask |= 1ULL << definition.gpio;
        }
    }
    inputs.mode = GPIO_MODE_INPUT;
    inputs.pull_up_en = GPIO_PULLUP_ENABLE;
    inputs.pull_down_en = GPIO_PULLDOWN_DISABLE;
    inputs.intr_type = GPIO_INTR_DISABLE;
    return gpio_config(&inputs);
}

esp_err_t ZectrixBoard::InitI2c() {
    i2c_master_bus_config_t config = {};
    config.i2c_port = I2C_NUM_0;
    config.sda_io_num = ZECTRIX_I2C_SDA;
    config.scl_io_num = ZECTRIX_I2C_SCL;
    config.clk_source = I2C_CLK_SRC_DEFAULT;
    config.glitch_ignore_cnt = 7;
    config.intr_priority = 0;
    config.trans_queue_depth = 0;
    config.flags.enable_internal_pullup = 1;
    return i2c_new_master_bus(&config, &i2c_bus_);
}

void ZectrixBoard::InitBatteryAdc() {
    adc_oneshot_unit_init_cfg_t unit_config = {};
    unit_config.unit_id = ADC_UNIT_1;
    if (adc_oneshot_new_unit(&unit_config, &adc_handle_) != ESP_OK) {
        adc_handle_ = nullptr;
        ESP_LOGW(kTag, "battery ADC unit initialization failed");
        return;
    }

    adc_oneshot_chan_cfg_t channel_config = {};
    channel_config.atten = ADC_ATTEN_DB_12;
    channel_config.bitwidth = ADC_BITWIDTH_12;
    if (adc_oneshot_config_channel(adc_handle_, kBatteryAdcChannel,
                                   &channel_config) != ESP_OK) {
        ESP_LOGW(kTag, "battery ADC channel configuration failed");
        return;
    }

    adc_cali_curve_fitting_config_t calibration_config = {};
    calibration_config.unit_id = ADC_UNIT_1;
    calibration_config.atten = ADC_ATTEN_DB_12;
    calibration_config.bitwidth = ADC_BITWIDTH_12;
    if (adc_cali_create_scheme_curve_fitting(&calibration_config,
                                              &adc_cali_) != ESP_OK) {
        adc_cali_ = nullptr;
        ESP_LOGW(kTag, "battery ADC calibration is unavailable");
    }
}

esp_err_t ZectrixBoard::Init() {
    esp_err_t err = InitPowerAndGpio();
    if (err != ESP_OK) {
        return err;
    }

    button_queue_ = xQueueCreate(16, sizeof(ZectrixButtonEvent));
    if (button_queue_ == nullptr) {
        return ESP_ERR_NO_MEM;
    }
    if (xTaskCreate(ButtonTaskEntry, "zectrix_buttons", 3072, this, 5,
                    &button_task_) != pdPASS) {
        button_task_ = nullptr;
        return ESP_ERR_NO_MEM;
    }

    InitBatteryAdc();
    const int64_t now_ms = esp_timer_get_time() / 1000;
    charge_status_.Init(CHARGE_DETECT_GPIO, CHARGE_FULL_GPIO, now_ms);
    ReadPowerSnapshot();

    err = InitI2c();
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "I2C initialization failed: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(kTag, "%s board initialized", ZECTRIX_BOARD_NAME);
    return ESP_OK;
}

void ZectrixBoard::ButtonTaskEntry(void* arg) {
    static_cast<ZectrixBoard*>(arg)->ButtonTask();
}

void ZectrixBoard::ButtonTask() {
    std::array<ButtonState, kButtons.size()> states = {};
    const TickType_t start = xTaskGetTickCount();
    for (size_t i = 0; i < kButtons.size(); ++i) {
        const int level = gpio_get_level(kButtons[i].gpio);
        states[i].stable_level = level;
        states[i].sampled_level = level;
        states[i].sampled_at = start;
        states[i].armed = level != 0;
    }

    while (true) {
        const TickType_t now = xTaskGetTickCount();
        for (size_t i = 0; i < kButtons.size(); ++i) {
            ButtonState& state = states[i];
            const ButtonDefinition& definition = kButtons[i];
            const int sampled = gpio_get_level(definition.gpio);
            if (sampled != state.sampled_level) {
                state.sampled_level = sampled;
                state.sampled_at = now;
            }

            if (sampled != state.stable_level &&
                now - state.sampled_at >= kButtonDebounce) {
                state.stable_level = sampled;
                if (sampled == 0) {
                    if (state.armed) {
                        state.pressed_at = now;
                        state.long_sent = false;
                        if (definition.click_on_press) {
                            const ZectrixButtonEvent event = {
                                definition.button,
                                ZectrixButtonAction::kClick};
                            xQueueSend(button_queue_, &event, 0);
                        }
                    }
                } else if (!state.armed) {
                    state.armed = true;
                } else if (!state.long_sent && !definition.click_on_press) {
                    const ZectrixButtonEvent event = {
                        definition.button, ZectrixButtonAction::kClick};
                    xQueueSend(button_queue_, &event, 0);
                }
            }

            if (state.armed && state.stable_level == 0 &&
                !state.long_sent) {
                const TickType_t threshold = definition.long_press;
                if (threshold != portMAX_DELAY &&
                    now - state.pressed_at >= threshold) {
                    state.long_sent = true;
                    const ZectrixButtonEvent event = {
                        definition.button, ZectrixButtonAction::kLongPress};
                    xQueueSend(button_queue_, &event, 0);
                }
            }
        }
        vTaskDelay(kButtonPoll);
    }
}

bool ZectrixBoard::WaitButton(ZectrixButtonEvent* event,
                              TickType_t timeout) {
    return event != nullptr && button_queue_ != nullptr &&
           xQueueReceive(button_queue_, event, timeout) == pdTRUE;
}

void ZectrixBoard::DrainButtons() {
    if (button_queue_ == nullptr) {
        return;
    }
    ZectrixButtonEvent event;
    while (xQueueReceive(button_queue_, &event, 0) == pdTRUE) {
    }
}

bool ZectrixBoard::IsBack(const ZectrixButtonEvent& event) {
#if defined(CONFIG_ZECTRIX_BOARD_ROCKBASE_PAPER4)
    return event.button == ZectrixButton::kUp &&
           event.action == ZectrixButtonAction::kLongPress;
#else
    return event.button == ZectrixButton::kOk &&
           event.action == ZectrixButtonAction::kLongPress;
#endif
}

bool ZectrixBoard::IsConfirm(const ZectrixButtonEvent& event) {
    if (event.button != ZectrixButton::kOk) {
        return false;
    }
#if defined(CONFIG_ZECTRIX_BOARD_ROCKBASE_PAPER4)
    // The AI key confirms on a click and on a long press.
    return true;
#else
    return event.action == ZectrixButtonAction::kClick;
#endif
}

bool ZectrixBoard::IsShutdown(const ZectrixButtonEvent& event) {
    return event.button == ZectrixButton::kDown &&
           event.action == ZectrixButtonAction::kLongPress;
}

bool ZectrixBoard::IsClick(const ZectrixButtonEvent& event) {
    return event.action == ZectrixButtonAction::kClick;
}

size_t ZectrixBoard::ButtonCount() {
    return kButtons.size();
}

ZectrixButton ZectrixBoard::ButtonAt(size_t index) {
    return index < kButtons.size() ? kButtons[index].button
                                   : ZectrixButton::kOk;
}

const char* ZectrixBoard::ButtonName(size_t index) {
    return index < kButtons.size() ? kButtons[index].name : "";
}

AudioCodec* ZectrixBoard::PrepareAudio() {
    if (audio_ == nullptr) {
        // esp_codec_dev expects the 8 bit shifted address and right shifts it
        // itself, so the library constant (0x30) must be used rather than the
        // 7 bit address 0x18 that the other devices on this bus use.
        audio_ = std::make_unique<Es8311AudioCodec>(
            i2c_bus_, I2C_NUM_0, ZECTRIX_AUDIO_SAMPLE_RATE,
            ZECTRIX_AUDIO_SAMPLE_RATE, ZECTRIX_AUDIO_MCLK,
            ZECTRIX_AUDIO_BCLK, ZECTRIX_AUDIO_WS, ZECTRIX_AUDIO_DOUT,
            ZECTRIX_AUDIO_DIN, ZECTRIX_AUDIO_PA, ES8311_CODEC_DEFAULT_ADDR);
    }
    if (!audio_started_) {
        audio_->Start();
        audio_->SetOutputVolume(80);
        audio_started_ = true;
    }
    return audio_.get();
}

bool ZectrixBoard::ReadBattery(uint16_t* voltage_mv, uint8_t* percent) {
    if (voltage_mv == nullptr || percent == nullptr || adc_handle_ == nullptr ||
        adc_cali_ == nullptr) {
        return false;
    }

#if !ZECTRIX_ADC_POWER_ALWAYS_ON
    gpio_set_level(ZECTRIX_ADC_POWER, 1);
    vTaskDelay(pdMS_TO_TICKS(5));
#endif

    bool ok = true;
    int voltage_sum = 0;
    for (int i = 0; i < 10; ++i) {
        int raw = 0;
        int pin_mv = 0;
        if (adc_oneshot_read(adc_handle_, kBatteryAdcChannel, &raw) != ESP_OK ||
            adc_cali_raw_to_voltage(adc_cali_, raw, &pin_mv) != ESP_OK) {
            ok = false;
            break;
        }
        voltage_sum += pin_mv * 2;
    }

#if !ZECTRIX_ADC_POWER_ALWAYS_ON
    gpio_set_level(ZECTRIX_ADC_POWER, 0);
#endif

    if (!ok) {
        return false;
    }

    const int average_mv = voltage_sum / 10;
    const int calculated =
        (-average_mv * average_mv + 9016 * average_mv - 19189000) / 10000;
    *voltage_mv = static_cast<uint16_t>(std::max(0, average_mv));
    *percent = static_cast<uint8_t>(std::clamp(calculated, 0, 100));
    return average_mv > 0;
}

ZectrixPowerSnapshot ZectrixBoard::ReadPowerSnapshot() {
    ZectrixPowerSnapshot result;
    result.battery_valid = ReadBattery(&result.battery_mv,
                                       &result.battery_percent);
    charge_status_.Tick(esp_timer_get_time() / 1000, result.battery_mv,
                        result.battery_valid);
    result.charge = charge_status_.Get();
    return result;
}

void ZectrixBoard::SetPowerLed(bool on) {
    (void)on;
}

void ZectrixBoard::SetAudioPower(bool on) {
    gpio_hold_dis(ZECTRIX_AUDIO_POWER);
    gpio_set_level(ZECTRIX_AUDIO_POWER, on ? 1 : 0);
    gpio_hold_en(ZECTRIX_AUDIO_POWER);
}

void ZectrixBoard::CutBatteryPower() {
}

uint64_t ZectrixBoard::PrepareDeepSleep() {
    // pinMode(INPUT_PULLUP) only programs the digital pads. The RTC IO mux has
    // its own pull registers, and the reset default leaves a current path
    // through the external 10k pull-up (~180 uA measured on this board), so
    // the RTC pulls are matched to the external one before sleeping.
    rtc_gpio_pullup_en(ZECTRIX_BUTTON_OK);
    rtc_gpio_pulldown_dis(ZECTRIX_BUTTON_OK);
    uint64_t mask = 1ULL << ZECTRIX_BUTTON_OK;
#if ZECTRIX_RTC_INT_CAN_WAKE
    rtc_gpio_pullup_en(ZECTRIX_RTC_INT_GPIO);
    rtc_gpio_pulldown_dis(ZECTRIX_RTC_INT_GPIO);
    mask |= 1ULL << ZECTRIX_RTC_INT_GPIO;
#endif

    // Rails off and latched: the CPU domain is unpowered during sleep, so an
    // unlatched gate would float and let the load come back.
    gpio_hold_dis(ZECTRIX_ADC_POWER);
    gpio_set_level(ZECTRIX_ADC_POWER, 0);
    gpio_hold_en(ZECTRIX_ADC_POWER);
    // The always-powered panel idles with CS high.
    gpio_hold_dis(ZECTRIX_EPD_PIN_CS);
    gpio_set_level(ZECTRIX_EPD_PIN_CS, 1);
    gpio_hold_en(ZECTRIX_EPD_PIN_CS);
    // UP (GPIO45) reverts to its reset pull-down in deep sleep and would fight
    // the board's 10k pull-up, so hold the input pull-up instead.
    if (ZECTRIX_BUTTON_UP != GPIO_NUM_NC) {
        gpio_set_direction(ZECTRIX_BUTTON_UP, GPIO_MODE_INPUT);
        gpio_pullup_en(ZECTRIX_BUTTON_UP);
        gpio_hold_en(ZECTRIX_BUTTON_UP);
    }
    gpio_deep_sleep_hold_en();
    return mask;
}
