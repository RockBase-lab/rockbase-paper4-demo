// SSD1683 driver for the GYE042A87 4.2" black/white e-paper panel used on
// the RockBase-iot NM-EPD-420-BW board.
//
// Command sequence follows the panel's documented behavior (Good Display
// GDEY042T81 family, controller datasheet SSD1683): 0x24/0x26 select the
// controller's "current"/"previous" image RAM banks, 0x22+0x20 trigger a
// full (0xF7/0xD7) or partial (0xFC) update, and the controller itself
// computes the waveform from the difference between the two RAM banks. This
// means partial refreshes must synchronize both image RAM banks after each
// update so the next differential waveform has the displayed image as its
// baseline.
#include "zectrix_epd.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <new>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

namespace {

constexpr char kTag[] = "zectrix_epd";
constexpr int kWidth = ZECTRIX_EPD_PANEL_WIDTH;
constexpr int kHeight = ZECTRIX_EPD_PANEL_HEIGHT;
constexpr int kBwStride = kWidth / 8;
constexpr size_t kMaxTransferSize = 1024;

class MutexGuard {
public:
    explicit MutexGuard(SemaphoreHandle_t mutex) : mutex_(mutex) {
        locked_ = mutex_ != nullptr && xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE;
    }
    ~MutexGuard() {
        if (locked_) {
            xSemaphoreGive(mutex_);
        }
    }
    bool locked() const { return locked_; }

private:
    SemaphoreHandle_t mutex_ = nullptr;
    bool locked_ = false;
};

uint8_t ReadPackedBit(const uint8_t* data, size_t stride, int x, int y) {
    return static_cast<uint8_t>((data[static_cast<size_t>(y) * stride + x / 8] >>
                                 (7 - (x & 7))) &
                                1U);
}

void WritePackedBit(uint8_t* data, size_t stride, int x, int y, uint8_t bit) {
    uint8_t& value = data[static_cast<size_t>(y) * stride + x / 8];
    const uint8_t mask = static_cast<uint8_t>(1U << (7 - (x & 7)));
    if (bit != 0) {
        value |= mask;
    } else {
        value &= static_cast<uint8_t>(~mask);
    }
}

}  // namespace

struct zectrix_epd_t {
    explicit zectrix_epd_t(const zectrix_epd_config_t& value) : config(value) {}

    zectrix_epd_config_t config = {};
    spi_device_handle_t spi = nullptr;
    SemaphoreHandle_t mutex = nullptr;
    uint8_t* shadow = nullptr;
    uint8_t* dma_buffer = nullptr;
    bool bus_initialized = false;
    bool powered = false;
    bool controller_ready = false;
    bool shadow_valid = false;

    void SetCs(int level) { gpio_set_level(config.pin_cs, level); }
    void SetDc(int level) { gpio_set_level(config.pin_dc, level); }
    void SetReset(int level) { gpio_set_level(config.pin_reset, level); }
    bool HasPowerPin() const { return config.pin_power >= 0; }

    esp_err_t Transmit(const uint8_t* data, size_t size) {
        if (spi == nullptr || data == nullptr || size == 0) {
            return ESP_ERR_INVALID_STATE;
        }
        size_t offset = 0;
        while (offset < size) {
            const size_t chunk = std::min(kMaxTransferSize, size - offset);
            spi_transaction_t transaction = {};
            transaction.length = chunk * 8;
            if (chunk <= sizeof(transaction.tx_data)) {
                transaction.flags = SPI_TRANS_USE_TXDATA;
                std::memcpy(transaction.tx_data, data + offset, chunk);
            } else {
                if (dma_buffer == nullptr) {
                    return ESP_ERR_INVALID_STATE;
                }
                std::memcpy(dma_buffer, data + offset, chunk);
                transaction.tx_buffer = dma_buffer;
            }
            const esp_err_t err = spi_device_polling_transmit(spi, &transaction);
            if (err != ESP_OK) {
                return err;
            }
            offset += chunk;
        }
        return ESP_OK;
    }

    esp_err_t SendCommand(uint8_t command) {
        SetDc(0);
        SetCs(0);
        const esp_err_t err = Transmit(&command, 1);
        SetCs(1);
        return err;
    }

    esp_err_t SendData(uint8_t data) {
        SetDc(1);
        SetCs(0);
        const esp_err_t err = Transmit(&data, 1);
        SetCs(1);
        return err;
    }

    esp_err_t SendBytes(const uint8_t* data, size_t size) {
        SetDc(1);
        SetCs(0);
        const esp_err_t err = Transmit(data, size);
        SetCs(1);
        return err;
    }

    // The SSD1683 BUSY line idles LOW and is driven HIGH while an operation
    // (reset, RAM load or update sequence) is in progress.
    esp_err_t WaitBusy(const char* operation) {
        const int64_t timeout_us = static_cast<int64_t>(config.busy_timeout_ms) * 1000;
        const int64_t start = esp_timer_get_time();
        while (gpio_get_level(config.pin_busy) == 1) {
            if (esp_timer_get_time() - start >= timeout_us) {
                ESP_LOGE(kTag, "BUSY timeout during %s", operation);
                return ESP_ERR_TIMEOUT;
            }
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        return ESP_OK;
    }

    esp_err_t HardwareReset() {
        SetReset(0);
        vTaskDelay(pdMS_TO_TICKS(10));
        SetReset(1);
        vTaskDelay(pdMS_TO_TICKS(10));
        return WaitBusy("reset");
    }

    esp_err_t SetRamArea(int x, int y, int w, int h) {
        esp_err_t err = SendCommand(0x11);  // RAM entry mode: X/Y increase
        if (err == ESP_OK) err = SendData(0x03);
        if (err == ESP_OK) err = SendCommand(0x44);  // RAM X start/end (byte units)
        if (err == ESP_OK) err = SendData(static_cast<uint8_t>(x / 8));
        if (err == ESP_OK) err = SendData(static_cast<uint8_t>((x + w - 1) / 8));
        if (err == ESP_OK) err = SendCommand(0x45);  // RAM Y start/end (pixel units)
        if (err == ESP_OK) err = SendData(static_cast<uint8_t>(y & 0xFF));
        if (err == ESP_OK) err = SendData(static_cast<uint8_t>((y >> 8) & 0xFF));
        if (err == ESP_OK) err = SendData(static_cast<uint8_t>((y + h - 1) & 0xFF));
        if (err == ESP_OK) err = SendData(static_cast<uint8_t>(((y + h - 1) >> 8) & 0xFF));
        if (err == ESP_OK) err = SendCommand(0x4E);  // RAM X address counter
        if (err == ESP_OK) err = SendData(static_cast<uint8_t>(x / 8));
        if (err == ESP_OK) err = SendCommand(0x4F);  // RAM Y address counter
        if (err == ESP_OK) err = SendData(static_cast<uint8_t>(y & 0xFF));
        if (err == ESP_OK) err = SendData(static_cast<uint8_t>((y >> 8) & 0xFF));
        return err;
    }

    esp_err_t InitDisplay() {
        esp_err_t err = HardwareReset();
        if (err == ESP_OK) err = SendCommand(0x12);  // SWRESET
        if (err == ESP_OK) err = WaitBusy("swreset");
        if (err == ESP_OK) err = SendCommand(0x01);  // driver output control, MUX=300
        if (err == ESP_OK) err = SendData(0x2B);
        if (err == ESP_OK) err = SendData(0x01);
        if (err == ESP_OK) err = SendData(0x00);
        if (err == ESP_OK) err = SendCommand(0x3C);  // border waveform
        if (err == ESP_OK) err = SendData(0x01);
        if (err == ESP_OK) err = SendCommand(0x18);  // use built-in temperature sensor
        if (err == ESP_OK) err = SendData(0x80);
        if (err == ESP_OK) err = SetRamArea(0, 0, kWidth, kHeight);
        controller_ready = err == ESP_OK;
        return err;
    }

    esp_err_t WriteImageBank(uint8_t command, const uint8_t* data, size_t size) {
        esp_err_t err = SendCommand(command);
        if (err == ESP_OK) err = SendBytes(data, size);
        return err;
    }

    esp_err_t UpdateFull() {
        esp_err_t err = SendCommand(0x21);  // display update control
        if (err == ESP_OK) err = SendData(0x40);  // bypass RED as 0
        if (err == ESP_OK) err = SendData(0x00);  // single chip
        if (err == ESP_OK) err = SendCommand(0x1A);  // write temperature register
        if (err == ESP_OK) err = SendData(0x64);
        if (err == ESP_OK) err = SendCommand(0x22);  // master activation mask (fast full)
        if (err == ESP_OK) err = SendData(0xD7);
        if (err == ESP_OK) err = SendCommand(0x20);  // master activation
        if (err == ESP_OK) err = WaitBusy("full refresh");
        return err;
    }

    esp_err_t UpdatePartial() {
        esp_err_t err = SendCommand(0x21);
        if (err == ESP_OK) err = SendData(0x00);
        if (err == ESP_OK) err = SendData(0x00);
        if (err == ESP_OK) err = SendCommand(0x22);  // master activation mask (partial)
        if (err == ESP_OK) err = SendData(0xFC);
        if (err == ESP_OK) err = SendCommand(0x20);
        if (err == ESP_OK) err = WaitBusy("partial refresh");
        return err;
    }

    esp_err_t PowerOnLocked() {
        if (HasPowerPin()) {
            gpio_hold_dis(config.pin_power);
            const esp_err_t rail_err = gpio_set_level(config.pin_power, 1);
            gpio_hold_en(config.pin_power);
            if (rail_err != ESP_OK) {
                return rail_err;
            }
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        powered = true;
        const esp_err_t err = InitDisplay();
        if (err != ESP_OK) {
            PowerOffLocked();
        }
        return err;
    }

    esp_err_t PowerOffLocked() {
        esp_err_t result = ESP_OK;
        if (powered && controller_ready && spi != nullptr) {
            result = SendCommand(0x22);
            if (result == ESP_OK) result = SendData(0x83);  // power off mask
            if (result == ESP_OK) result = SendCommand(0x20);
            if (result == ESP_OK) result = WaitBusy("power off");
        }
        if (HasPowerPin()) {
            gpio_hold_dis(config.pin_power);
            const esp_err_t rail_err = gpio_set_level(config.pin_power, 0);
            gpio_hold_en(config.pin_power);
            if (result == ESP_OK) result = rail_err;
        }
        powered = false;
        controller_ready = false;
        return result;
    }
};

extern "C" void zectrix_epd_get_default_config(zectrix_epd_config_t* config) {
    if (config == nullptr) {
        return;
    }
    *config = {};
    // RockBase-iot NM-EPD-420-BW: EPD panel on the dedicated FSPI (SPI2) bus.
    config->spi_host = SPI2_HOST;
    config->pin_sclk = GPIO_NUM_2;
    config->pin_mosi = GPIO_NUM_1;
    config->pin_cs = GPIO_NUM_46;
    config->pin_dc = GPIO_NUM_4;
    config->pin_reset = GPIO_NUM_5;
    config->pin_busy = GPIO_NUM_6;
    config->pin_power = static_cast<gpio_num_t>(-1);  // no dedicated panel rail
    config->spi_clock_hz = 10 * 1000 * 1000;
    config->busy_timeout_ms = 10000;
    config->initialize_spi_bus = true;
}

extern "C" esp_err_t zectrix_epd_new(const zectrix_epd_config_t* config,
                                      zectrix_epd_handle_t* out_handle) {
    if (out_handle != nullptr) {
        *out_handle = nullptr;
    }
    if (config == nullptr || out_handle == nullptr || config->spi_clock_hz <= 0 ||
        config->busy_timeout_ms == 0 ||
        !GPIO_IS_VALID_OUTPUT_GPIO(config->pin_cs) ||
        !GPIO_IS_VALID_OUTPUT_GPIO(config->pin_dc) ||
        !GPIO_IS_VALID_OUTPUT_GPIO(config->pin_reset) ||
        !GPIO_IS_VALID_GPIO(config->pin_busy) ||
        !GPIO_IS_VALID_OUTPUT_GPIO(config->pin_mosi) ||
        !GPIO_IS_VALID_OUTPUT_GPIO(config->pin_sclk) ||
        (config->pin_power >= 0 && !GPIO_IS_VALID_OUTPUT_GPIO(config->pin_power))) {
        return ESP_ERR_INVALID_ARG;
    }
    auto* epd = new (std::nothrow) zectrix_epd_t(*config);
    if (epd == nullptr) {
        return ESP_ERR_NO_MEM;
    }
    epd->mutex = xSemaphoreCreateMutex();
    epd->shadow = static_cast<uint8_t*>(
        heap_caps_malloc(ZECTRIX_EPD_1BPP_FRAME_BYTES, MALLOC_CAP_8BIT));
    epd->dma_buffer = static_cast<uint8_t*>(heap_caps_malloc(
        kMaxTransferSize, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    if (epd->mutex == nullptr || epd->shadow == nullptr || epd->dma_buffer == nullptr) {
        if (epd->mutex != nullptr) vSemaphoreDelete(epd->mutex);
        if (epd->shadow != nullptr) heap_caps_free(epd->shadow);
        if (epd->dma_buffer != nullptr) heap_caps_free(epd->dma_buffer);
        delete epd;
        return ESP_ERR_NO_MEM;
    }
    std::memset(epd->shadow, 0xFF, ZECTRIX_EPD_1BPP_FRAME_BYTES);

    gpio_config_t output = {};
    output.pin_bit_mask = (1ULL << config->pin_cs) | (1ULL << config->pin_dc) |
                          (1ULL << config->pin_reset);
    if (config->pin_power >= 0) {
        output.pin_bit_mask |= 1ULL << config->pin_power;
    }
    output.mode = GPIO_MODE_OUTPUT;
    output.pull_up_en = GPIO_PULLUP_ENABLE;
    esp_err_t err = gpio_config(&output);
    gpio_config_t input = {};
    input.pin_bit_mask = 1ULL << config->pin_busy;
    input.mode = GPIO_MODE_INPUT;
    input.pull_up_en = GPIO_PULLUP_DISABLE;
    input.pull_down_en = GPIO_PULLDOWN_ENABLE;
    if (err == ESP_OK) err = gpio_config(&input);
    if (err == ESP_OK) {
        epd->SetCs(1);
        epd->SetDc(1);
        epd->SetReset(1);
        if (config->pin_power >= 0) {
            gpio_hold_dis(config->pin_power);
            err = gpio_set_level(config->pin_power, 0);
            gpio_hold_en(config->pin_power);
        }
    }
    if (err == ESP_OK && config->initialize_spi_bus) {
        spi_bus_config_t bus_config = {};
        bus_config.mosi_io_num = config->pin_mosi;
        bus_config.miso_io_num = -1;
        bus_config.sclk_io_num = config->pin_sclk;
        bus_config.quadwp_io_num = -1;
        bus_config.quadhd_io_num = -1;
        bus_config.max_transfer_sz = kMaxTransferSize;
        err = spi_bus_initialize(config->spi_host, &bus_config, SPI_DMA_CH_AUTO);
        epd->bus_initialized = err == ESP_OK;
    }
    if (err == ESP_OK) {
        spi_device_interface_config_t device_config = {};
        device_config.spics_io_num = -1;
        device_config.clock_speed_hz = config->spi_clock_hz;
        device_config.mode = 0;
        device_config.queue_size = 1;
        err = spi_bus_add_device(config->spi_host, &device_config, &epd->spi);
    }
    if (err != ESP_OK) {
        if (epd->spi != nullptr) spi_bus_remove_device(epd->spi);
        if (epd->bus_initialized) spi_bus_free(config->spi_host);
        vSemaphoreDelete(epd->mutex);
        heap_caps_free(epd->shadow);
        heap_caps_free(epd->dma_buffer);
        delete epd;
        return err;
    }
    *out_handle = epd;
    return ESP_OK;
}

extern "C" esp_err_t zectrix_epd_del(zectrix_epd_handle_t handle) {
    if (handle == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t result = handle->PowerOffLocked();
    if (handle->spi != nullptr) {
        const esp_err_t err = spi_bus_remove_device(handle->spi);
        if (result == ESP_OK) result = err;
        handle->spi = nullptr;
    }
    if (handle->bus_initialized) {
        const esp_err_t err = spi_bus_free(handle->config.spi_host);
        if (result == ESP_OK) result = err;
    }
    vSemaphoreDelete(handle->mutex);
    heap_caps_free(handle->shadow);
    heap_caps_free(handle->dma_buffer);
    delete handle;
    return result;
}

extern "C" esp_err_t zectrix_epd_power_on(zectrix_epd_handle_t handle) {
    if (handle == nullptr) return ESP_ERR_INVALID_ARG;
    MutexGuard guard(handle->mutex);
    return guard.locked() ? handle->PowerOnLocked() : ESP_FAIL;
}

extern "C" esp_err_t zectrix_epd_power_off(zectrix_epd_handle_t handle) {
    if (handle == nullptr) return ESP_ERR_INVALID_ARG;
    MutexGuard guard(handle->mutex);
    return guard.locked() ? handle->PowerOffLocked() : ESP_FAIL;
}

extern "C" bool zectrix_epd_is_powered(zectrix_epd_handle_t handle) {
    if (handle == nullptr) return false;
    MutexGuard guard(handle->mutex);
    return guard.locked() && handle->powered;
}

extern "C" esp_err_t zectrix_epd_refresh_full_1bpp(zectrix_epd_handle_t handle,
                                                    const uint8_t* framebuffer,
                                                    size_t framebuffer_size) {
    if (handle == nullptr || framebuffer == nullptr ||
        framebuffer_size != ZECTRIX_EPD_1BPP_FRAME_BYTES) {
        return ESP_ERR_INVALID_ARG;
    }
    MutexGuard guard(handle->mutex);
    if (!guard.locked()) return ESP_FAIL;
    if (!handle->powered || !handle->controller_ready) return ESP_ERR_INVALID_STATE;

    const int64_t refresh_start_us = esp_timer_get_time();

    // Load the same frame into both the "previous" and "current" RAM banks so
    // the controller's differential waveform sees no stale ghosting and a
    // valid baseline is left in place for a following partial refresh.
    esp_err_t err = handle->SetRamArea(0, 0, kWidth, kHeight);
    if (err == ESP_OK) err = handle->WriteImageBank(
        0x26, framebuffer, ZECTRIX_EPD_1BPP_FRAME_BYTES);
    if (err == ESP_OK) err = handle->SetRamArea(0, 0, kWidth, kHeight);
    if (err == ESP_OK) err = handle->WriteImageBank(
        0x24, framebuffer, ZECTRIX_EPD_1BPP_FRAME_BYTES);
    if (err == ESP_OK) err = handle->UpdateFull();
    if (err == ESP_OK) {
        std::memcpy(handle->shadow, framebuffer, framebuffer_size);
        handle->shadow_valid = true;
    } else {
        handle->shadow_valid = false;
    }
    ESP_LOGI(kTag, "full refresh finished in %lld ms: %s",
             static_cast<long long>((esp_timer_get_time() - refresh_start_us) / 1000),
             esp_err_to_name(err));
    return err;
}

extern "C" esp_err_t zectrix_epd_refresh_partial_1bpp(
    zectrix_epd_handle_t handle, const zectrix_epd_rect_t* rect,
    const uint8_t* pixels, size_t pixels_size) {
    if (handle == nullptr || rect == nullptr || pixels == nullptr || rect->x < 0 ||
        rect->y < 0 || rect->width <= 0 || rect->height <= 0 ||
        (rect->x & 7) != 0 || (rect->width & 7) != 0 ||
        rect->x + rect->width > kWidth || rect->y + rect->height > kHeight) {
        return ESP_ERR_INVALID_ARG;
    }
    const size_t source_stride = static_cast<size_t>(rect->width / 8);
    if (pixels_size != source_stride * static_cast<size_t>(rect->height)) {
        return ESP_ERR_INVALID_SIZE;
    }
    MutexGuard guard(handle->mutex);
    if (!guard.locked()) return ESP_FAIL;
    if (!handle->powered || !handle->controller_ready || !handle->shadow_valid) {
        return ESP_ERR_INVALID_STATE;
    }

    const int64_t refresh_start_us = esp_timer_get_time();

    esp_err_t err = handle->SetRamArea(rect->x, rect->y, rect->width, rect->height);
    if (err == ESP_OK) err = handle->SendCommand(0x24);
    if (err == ESP_OK) err = handle->SendBytes(pixels, pixels_size);
    if (err == ESP_OK) err = handle->UpdatePartial();
    // SSD1683 does not automatically copy current RAM to previous RAM after
    // a partial update. Mirror the new window to both banks before the next
    // update so later differential waveforms retain earlier footprints.
    if (err == ESP_OK) err = handle->SetRamArea(rect->x, rect->y, rect->width, rect->height);
    if (err == ESP_OK) err = handle->WriteImageBank(0x24, pixels, pixels_size);
    if (err == ESP_OK) err = handle->SetRamArea(rect->x, rect->y, rect->width, rect->height);
    if (err == ESP_OK) err = handle->WriteImageBank(0x26, pixels, pixels_size);
    if (err == ESP_OK) {
        for (int y = 0; y < rect->height; ++y) {
            for (int x = 0; x < rect->width; ++x) {
                WritePackedBit(handle->shadow, kBwStride, rect->x + x, rect->y + y,
                               ReadPackedBit(pixels, source_stride, x, y));
            }
        }
    } else {
        // A timeout can leave the physical window partially updated. Refuse
        // further partial refreshes until a full 1bpp refresh re-establishes
        // a trustworthy baseline in both controller RAM banks.
        handle->shadow_valid = false;
    }
    ESP_LOGI(kTag, "partial refresh finished in %lld ms: %s",
             static_cast<long long>((esp_timer_get_time() - refresh_start_us) / 1000),
             esp_err_to_name(err));
    return err;
}
