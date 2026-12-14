// E-paper driver for the 4.2" 400x300 modules used on the RockBase-iot
// NM-EPD-420 board. Two controller families share the same wiring:
//
//   SSD1683  - Good Display GYE042A87 (the original NM-EPD-420-BW panel).
//   UC8176   - Qingyue KEGM042001M05 / PV420022 with an SE8340 driver IC.
//              The SE8340 documents the UltraChip UC8176-V2 command set
//              (0x11 entry mode, 0x44/0x45 RAM window, 0x24/0x26 image RAM,
//              0x22 master-activation mask + 0x20 activate), so the UC8176
//              sequence drives it.
//
// Both controllers keep two image RAM banks. 0x24 ("current"/black bank) and
// 0x26 ("previous"/colour bank) are compared by the controller to build the
// waveform. In 1bpp mode both banks receive the same frame so a following
// differential (partial) update has a trustworthy baseline. In 4-level mode
// the two banks become the two bits of the pixel value, and the waveform comes
// from a custom LUT uploaded through 0x32 instead of the OTP black/white LUT.
//
// Build split: the UC8176 / SE8340 sequences (initialisation, streaming
// partial profile, cadence limit) live behind ZECTRIX_EPD_UC8176_ENABLED,
// which Kconfig sets only for the CONFIG_ZECTRIX_EPD_PANEL_UC8176 panel
// choice. The 4-level path is gated separately by
// ZECTRIX_EPD_GRAY4_ENABLED because both controllers accept the 0x32 LUT
// with the two banks as the two bit planes.
#include "zectrix_epd.h"
#include "zectrix_epd_frame.h"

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
#if ZECTRIX_EPD_GRAY4_ENABLED
constexpr int kGray4Stride = kWidth / 4;
#endif
constexpr size_t kMaxTransferSize = 1024;
#if ZECTRIX_EPD_UC8176_ENABLED
// The KEGM042001M05 datasheet asks for one global update after every 10
// partial updates (note 4 in section 9.4.2).
constexpr int kUc8176PartialLimit = 10;
#endif

#if ZECTRIX_EPD_GRAY4_ENABLED

// 4-level waveform for 400x300 UC8176-class panels, as published by Waveshare
// for the "4.2inch e-Paper V2" module (MIT licensed, see
// THIRD_PARTY_NOTICES.md). Layout expected by the 0x32 block:
//   227 bytes  -> 0x32 (VS/TP/RP/SR/FR/XON for LUT0..LUT4)
//   1 byte     -> 0x3F (LUT end option)
//   1 byte     -> 0x03 (VGH)
//   3 bytes    -> 0x04 (VSH1, VSH2, VSL)
//   1 byte     -> 0x2C (VCOM)
// Panel-specific waveforms differ; use zectrix_epd_set_gray4_lut() to replace
// this table with the one supplied by the panel vendor.
constexpr std::array<uint8_t, ZECTRIX_EPD_4GRAY_LUT_BYTES> kDefaultGray4Lut = {
    // LUT0 - VCOM
    0x01, 0x0A, 0x1B, 0x0F, 0x03, 0x01, 0x01,
    0x05, 0x0A, 0x01, 0x0A, 0x01, 0x01, 0x01,
    0x05, 0x08, 0x03, 0x02, 0x04, 0x01, 0x01,
    0x01, 0x04, 0x04, 0x02, 0x00, 0x01, 0x01,
    0x01, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01,
    0x01, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01,
    // LUT1 - white
    0x01, 0x0A, 0x1B, 0x0F, 0x03, 0x01, 0x01,
    0x05, 0x4A, 0x01, 0x8A, 0x01, 0x01, 0x01,
    0x05, 0x48, 0x03, 0x82, 0x84, 0x01, 0x01,
    0x01, 0x84, 0x84, 0x82, 0x00, 0x01, 0x01,
    0x01, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01,
    0x01, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01,
    // LUT2 - light gray
    0x01, 0x0A, 0x1B, 0x8F, 0x03, 0x01, 0x01,
    0x05, 0x4A, 0x01, 0x8A, 0x01, 0x01, 0x01,
    0x05, 0x48, 0x83, 0x82, 0x04, 0x01, 0x01,
    0x01, 0x04, 0x04, 0x02, 0x00, 0x01, 0x01,
    0x01, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01,
    0x01, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01,
    // LUT3 - dark gray
    0x01, 0x8A, 0x1B, 0x8F, 0x03, 0x01, 0x01,
    0x05, 0x4A, 0x01, 0x8A, 0x01, 0x01, 0x01,
    0x05, 0x48, 0x83, 0x02, 0x04, 0x01, 0x01,
    0x01, 0x04, 0x04, 0x02, 0x00, 0x01, 0x01,
    0x01, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01,
    0x01, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01,
    // LUT4 - black
    0x01, 0x8A, 0x9B, 0x8F, 0x03, 0x01, 0x01,
    0x05, 0x4A, 0x01, 0x8A, 0x01, 0x01, 0x01,
    0x05, 0x48, 0x03, 0x42, 0x04, 0x01, 0x01,
    0x01, 0x04, 0x04, 0x42, 0x00, 0x01, 0x01,
    0x01, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01,
    0x01, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01,
    // 0x32 block tail, 0x3F, VGH, VSH1, VSH2, VSL, VCOM
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x02, 0x00, 0x00, 0x07, 0x17, 0x41, 0xA8,
    0x32, 0x30,
};

#endif  // ZECTRIX_EPD_GRAY4_ENABLED

/** Panel state machine: which initialisation is currently loaded. */
enum class PanelMode {
    kNone,
    kBw,
    kGray4,
};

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

#if ZECTRIX_EPD_GRAY4_ENABLED

/**
 * Collapse one 2bpp source byte (4 pixels, 2 bits each) into 4 bits of a
 * single-bit-plane byte. bit_index 0 is the LSB of the pixel value (0x24 bank)
 * and 1 is the MSB (0x26 bank).
 */
uint8_t ExtractGray4Nibble(uint8_t source, int bit_index) {
    uint8_t out = 0;
    for (int pixel = 0; pixel < 4; ++pixel) {
        const int shift = 6 - 2 * pixel + bit_index;
        out = static_cast<uint8_t>((out << 1) | ((source >> shift) & 1));
    }
    return out;
}

uint8_t BuildGray4PlaneByte(const uint8_t* source, int bit_index) {
    return static_cast<uint8_t>((ExtractGray4Nibble(source[0], bit_index) << 4) |
                                ExtractGray4Nibble(source[1], bit_index));
}

#endif  // ZECTRIX_EPD_GRAY4_ENABLED

}  // namespace

struct zectrix_epd_t {
    explicit zectrix_epd_t(const zectrix_epd_config_t& value) : config(value) {
#if ZECTRIX_EPD_GRAY4_ENABLED
        std::copy(kDefaultGray4Lut.begin(), kDefaultGray4Lut.end(),
                  gray4_lut.begin());
#endif
    }

    zectrix_epd_config_t config = {};
    spi_device_handle_t spi = nullptr;
    SemaphoreHandle_t mutex = nullptr;
    uint8_t* shadow = nullptr;
    uint8_t* dma_buffer = nullptr;
    bool bus_initialized = false;
    bool powered = false;
    bool controller_ready = false;
    bool shadow_valid = false;
    PanelMode mode = PanelMode::kNone;
    int partial_since_full = 0;
    zectrix_epd_partial_profile_t partial_profile = ZECTRIX_EPD_PARTIAL_BASELINE;
    bool stream_ready = false;
    bool stats_valid = false;
    zectrix_epd_refresh_stats_t stats = {};
#if ZECTRIX_EPD_UC8176_ENABLED
    uint16_t partial_refresh_limit = kUc8176PartialLimit;
#endif
#if ZECTRIX_EPD_GRAY4_ENABLED
    std::array<uint8_t, ZECTRIX_EPD_4GRAY_LUT_BYTES> gray4_lut = {};
#endif

    bool IsUc8176() const {
        return config.controller == ZECTRIX_EPD_CONTROLLER_UC8176;
    }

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

    // BUSY idles LOW and is driven HIGH while an operation (reset, RAM load or
    // update sequence) is in progress, on both controllers.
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

    esp_err_t InitSsd1683() {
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
        return err;
    }

#if ZECTRIX_EPD_UC8176_ENABLED

    // UC8176 / SE8340 black-and-white initialisation. The OTP waveform is
    // reused, so only the update-control, border and RAM addressing registers
    // are programmed.
    esp_err_t InitUc8176Bw() {
        esp_err_t err = HardwareReset();
        if (err == ESP_OK) err = SendCommand(0x12);  // SWRESET
        if (err == ESP_OK) err = WaitBusy("swreset");
        if (err == ESP_OK) err = SendCommand(0x21);  // display update control
        if (err == ESP_OK) err = SendData(0x40);     // bypass RED RAM as 0
        if (err == ESP_OK) err = SendData(0x00);
        if (err == ESP_OK) err = SendCommand(0x3C);  // border waveform, follow image
        if (err == ESP_OK) err = SendData(0x05);
        if (err == ESP_OK) err = SetRamArea(0, 0, kWidth, kHeight);
        return err;
    }

#endif  // ZECTRIX_EPD_UC8176_ENABLED

#if ZECTRIX_EPD_GRAY4_ENABLED

    esp_err_t WriteGray4Lut() {
        const uint8_t* lut = gray4_lut.data();
        esp_err_t err = SendCommand(0x32);
        if (err == ESP_OK) err = SendBytes(lut, 227);
        if (err == ESP_OK) err = SendCommand(0x3F);  // LUT end option
        if (err == ESP_OK) err = SendData(lut[227]);
        if (err == ESP_OK) err = SendCommand(0x03);  // VGH
        if (err == ESP_OK) err = SendData(lut[228]);
        if (err == ESP_OK) err = SendCommand(0x04);  // VSH1 / VSH2 / VSL
        if (err == ESP_OK) err = SendData(lut[229]);
        if (err == ESP_OK) err = SendData(lut[230]);
        if (err == ESP_OK) err = SendData(lut[231]);
        if (err == ESP_OK) err = SendCommand(0x2C);  // VCOM
        if (err == ESP_OK) err = SendData(lut[232]);
        return err;
    }

    // UC8176 / SE8340 4-level initialisation: same as the black/white path but
    // with the booster and the custom 4-level LUT loaded after SWRESET wipes
    // the OTP waveform out of the LUT registers.
    esp_err_t InitUc8176Gray4() {
        esp_err_t err = HardwareReset();
        if (err == ESP_OK) err = SendCommand(0x12);
        if (err == ESP_OK) err = WaitBusy("swreset");
        if (err == ESP_OK) err = SendCommand(0x21);
        if (err == ESP_OK) err = SendData(0x00);
        if (err == ESP_OK) err = SendData(0x00);
        if (err == ESP_OK) err = SendCommand(0x3C);  // border driven by the LUT
        if (err == ESP_OK) err = SendData(0x03);
        if (err == ESP_OK) err = SendCommand(0x0C);  // booster soft start
        if (err == ESP_OK) err = SendData(0x8B);
        if (err == ESP_OK) err = SendData(0x9C);
        if (err == ESP_OK) err = SendData(0xA4);
        if (err == ESP_OK) err = SendData(0x0F);
        if (err == ESP_OK) err = WriteGray4Lut();
        if (err == ESP_OK) err = SetRamArea(0, 0, kWidth, kHeight);
        return err;
    }

    // SSD1683 4-level initialisation: the same booster and 0x32 LUT as the
    // UC8176 path, plus the driver-output-control (MUX) and built-in
    // temperature sensor the SSD1683 needs after SWRESET.
    esp_err_t InitSsd1683Gray4() {
        esp_err_t err = HardwareReset();
        if (err == ESP_OK) err = SendCommand(0x12);  // SWRESET
        if (err == ESP_OK) err = WaitBusy("swreset");
        if (err == ESP_OK) err = SendCommand(0x01);  // driver output control, MUX=300
        if (err == ESP_OK) err = SendData(0x2B);
        if (err == ESP_OK) err = SendData(0x01);
        if (err == ESP_OK) err = SendData(0x00);
        if (err == ESP_OK) err = SendCommand(0x18);  // use built-in temperature sensor
        if (err == ESP_OK) err = SendData(0x80);
        if (err == ESP_OK) err = SendCommand(0x21);  // display update control
        if (err == ESP_OK) err = SendData(0x00);
        if (err == ESP_OK) err = SendData(0x00);
        if (err == ESP_OK) err = SendCommand(0x3C);  // border driven by the LUT
        if (err == ESP_OK) err = SendData(0x03);
        if (err == ESP_OK) err = SendCommand(0x0C);  // booster soft start
        if (err == ESP_OK) err = SendData(0x8B);
        if (err == ESP_OK) err = SendData(0x9C);
        if (err == ESP_OK) err = SendData(0xA4);
        if (err == ESP_OK) err = SendData(0x0F);
        if (err == ESP_OK) err = WriteGray4Lut();
        if (err == ESP_OK) err = SetRamArea(0, 0, kWidth, kHeight);
        return err;
    }

    esp_err_t InitGray4() {
        return IsUc8176() ? InitUc8176Gray4() : InitSsd1683Gray4();
    }

#endif  // ZECTRIX_EPD_GRAY4_ENABLED

    esp_err_t InitBw() {
        stream_ready = false;
        shadow_valid = false;
#if ZECTRIX_EPD_UC8176_ENABLED
        const esp_err_t err = IsUc8176() ? InitUc8176Bw() : InitSsd1683();
#else
        const esp_err_t err = InitSsd1683();
#endif
        mode = err == ESP_OK ? PanelMode::kBw : PanelMode::kNone;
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
#if ZECTRIX_EPD_UC8176_ENABLED
        if (!IsUc8176()) {
            if (err == ESP_OK) err = SendCommand(0x1A);  // write temperature register
            if (err == ESP_OK) err = SendData(0x64);
        }
#endif
        if (err == ESP_OK) err = SendCommand(0x22);  // master activation mask
        // SSD1683 keeps the fast full mask (display mode 2); the KEGM042001M05
        // datasheet's global update uses the plain 0xF7 mask.
#if ZECTRIX_EPD_UC8176_ENABLED
        if (err == ESP_OK) err = SendData(IsUc8176() ? 0xF7 : 0xD7);
#else
        if (err == ESP_OK) err = SendData(0xD7);
#endif
        if (err == ESP_OK) err = SendCommand(0x20);  // master activation
        if (err == ESP_OK) err = WaitBusy("full refresh");
        return err;
    }

    esp_err_t UpdatePartial() {
        esp_err_t err = SendCommand(0x21);
        if (err == ESP_OK) err = SendData(0x00);
        if (err == ESP_OK) err = SendData(0x00);
        if (err == ESP_OK) err = SendCommand(0x22);  // master activation mask (partial)
#if ZECTRIX_EPD_UC8176_ENABLED
        if (err == ESP_OK) err = SendData(IsUc8176() ? 0xFF : 0xFC);
#else
        if (err == ESP_OK) err = SendData(0xFC);
#endif
        if (err == ESP_OK) err = SendCommand(0x20);
        if (err == ESP_OK) err = WaitBusy("partial refresh");
        return err;
    }

    // SSD1683 partial refresh: load the new window into 0x24, run the
    // differential update, then mirror the window into both banks so later
    // partial cycles keep the earlier content (the controller does not copy
    // current RAM into previous RAM by itself).
    esp_err_t RefreshPartialSsd1683(const zectrix_epd_rect_t* rect,
                                    const uint8_t* pixels, size_t pixels_size) {
        esp_err_t err = SetRamArea(rect->x, rect->y, rect->width, rect->height);
        if (err == ESP_OK) err = SendCommand(0x24);
        if (err == ESP_OK) err = SendBytes(pixels, pixels_size);
        if (err == ESP_OK) err = UpdatePartial();
        if (err == ESP_OK) {
            err = SetRamArea(rect->x, rect->y, rect->width, rect->height);
            if (err == ESP_OK) err = WriteImageBank(0x24, pixels, pixels_size);
            if (err == ESP_OK) err = SetRamArea(rect->x, rect->y, rect->width, rect->height);
            if (err == ESP_OK) err = WriteImageBank(0x26, pixels, pixels_size);
        }
        if (err == ESP_OK) {
            zectrix_epd_frame::MergeWindow(shadow, kWidth, rect->x, rect->y,
                                            rect->width, rect->height, pixels);
        }
        return err;
    }

#if ZECTRIX_EPD_GRAY4_ENABLED

    esp_err_t UpdateGray4() {
        esp_err_t err = SendCommand(0x21);
        if (err == ESP_OK) err = SendData(0x00);
        if (err == ESP_OK) err = SendData(0x00);
        if (err == ESP_OK) err = SendCommand(0x22);  // master activation mask (4-level)
        if (err == ESP_OK) err = SendData(0xCF);
        if (err == ESP_OK) err = SendCommand(0x20);
        if (err == ESP_OK) err = WaitBusy("4-level refresh");
        return err;
    }

    // Stream one bit plane of a 2bpp frame into an image RAM bank. The frame is
    // not buffered: each row is expanded into a 50-byte plane line and pushed
    // out immediately, so a 4-level refresh costs no extra RAM.
    esp_err_t WriteGray4Plane(uint8_t command, const uint8_t* framebuffer,
                              int bit_index) {
        esp_err_t err = SetRamArea(0, 0, kWidth, kHeight);
        if (err == ESP_OK) err = SendCommand(command);
        std::array<uint8_t, kBwStride> line = {};
        for (int y = 0; y < kHeight && err == ESP_OK; ++y) {
            const uint8_t* source = framebuffer + static_cast<size_t>(y) * kGray4Stride;
            for (int i = 0; i < kBwStride; ++i) {
                line[i] = BuildGray4PlaneByte(source + i * 2, bit_index);
            }
            err = SendBytes(line.data(), line.size());
        }
        return err;
    }

    // Write only the requested OLD region without allocating a full frame.
    // Keep CS asserted across chunks; Transmit owns the separate DMA buffer.
#endif  // ZECTRIX_EPD_GRAY4_ENABLED

#if ZECTRIX_EPD_UC8176_ENABLED

    esp_err_t WriteShadowWindow(const zectrix_epd_rect_t* rect) {
        esp_err_t err = SetRamArea(rect->x, rect->y, rect->width, rect->height);
        if (err == ESP_OK) err = SendCommand(0x26);
        if (err != ESP_OK) return err;
        if (rect->width == kWidth) {
            return SendBytes(shadow + rect->y * kBwStride,
                             static_cast<size_t>(kBwStride) * rect->height);
        }
        std::array<uint8_t, 256> packed = {};
        size_t used = 0;
        SetDc(1);
        SetCs(0);
        for (int y = 0; y < rect->height && err == ESP_OK; ++y) {
            const uint8_t* row = shadow + (rect->y + y) * kBwStride + rect->x / 8;
            for (int x = 0; x < rect->width / 8; ++x) {
                packed[used++] = row[x];
                if (used == packed.size()) {
                    err = Transmit(packed.data(), used);
                    used = 0;
                    if (err != ESP_OK) break;
                }
            }
        }
        if (err == ESP_OK && used != 0) err = Transmit(packed.data(), used);
        SetCs(1);
        return err;
    }

    // Baseline rewrites both complete banks and uses the original C0/FF
    // sequence. Experiments preserve OTP but use FC, retaining oscillator/
    // clock (not the analog supply). First partial still preactivates C0.
    esp_err_t RefreshPartialUc8176(const zectrix_epd_rect_t* rect,
                                   const uint8_t* pixels) {
        const bool streaming = partial_profile != ZECTRIX_EPD_PARTIAL_BASELINE;
        const bool windowed = partial_profile == ZECTRIX_EPD_PARTIAL_WINDOW;
        const zectrix_epd_rect_t full = {0, 0, kWidth, kHeight};
        const zectrix_epd_rect_t* area = windowed ? rect : &full;
        const int64_t start = esp_timer_get_time();
        esp_err_t err = SendCommand(0x3C);
        if (err == ESP_OK) err = SendData(0x80);
        if (err == ESP_OK) err = SendCommand(0x21);
        if (err == ESP_OK) err = SendData(0x00);
        if (err == ESP_OK) err = SendData(0x00);
        if (!streaming || !stream_ready) {
            if (err == ESP_OK) err = SendCommand(0x22);
            if (err == ESP_OK) err = SendData(0xC0);
            if (err == ESP_OK) err = SendCommand(0x20);
            if (err == ESP_OK) err = WaitBusy("partial power on");
        }
        const int64_t after_setup = esp_timer_get_time();
        if (err == ESP_OK) err = WriteShadowWindow(area);
        const int64_t after_old = esp_timer_get_time();
        if (err == ESP_OK) {
            zectrix_epd_frame::MergeWindow(shadow, kWidth, rect->x, rect->y,
                                            rect->width, rect->height, pixels);
        }
        const int64_t after_merge = esp_timer_get_time();
        if (err == ESP_OK) err = SetRamArea(area->x, area->y, area->width, area->height);
        if (err == ESP_OK) {
            err = windowed ? WriteImageBank(0x24, pixels,
                static_cast<size_t>(rect->width / 8) * rect->height)
                : WriteImageBank(0x24, shadow, ZECTRIX_EPD_1BPP_FRAME_BYTES);
        }
        const int64_t after_new = esp_timer_get_time();
        if (err == ESP_OK) err = SendCommand(0x22);
        if (err == ESP_OK) err = SendData(streaming ? 0xFC : 0xFF);
        if (err == ESP_OK) err = SendCommand(0x20);
        if (err == ESP_OK) err = WaitBusy("partial refresh");
        const int64_t end = esp_timer_get_time();
        stream_ready = streaming && err == ESP_OK;
        stats.setup_us = after_setup - start;
        stats.old_ram_us = after_old - after_setup;
        stats.merge_us = after_merge - after_old;
        stats.new_ram_us = after_new - after_merge;
        stats.waveform_us = end - after_new;
        stats.ram_bytes = 2 * (area->width / 8) * area->height;
        stats.window = *area;
        return err;
    }

#endif  // ZECTRIX_EPD_UC8176_ENABLED

    esp_err_t RefreshFullLocked(const uint8_t* framebuffer, size_t size) {
        if (framebuffer == nullptr || size != ZECTRIX_EPD_1BPP_FRAME_BYTES) {
            return ESP_ERR_INVALID_ARG;
        }
        if (!powered || !controller_ready) {
            return ESP_ERR_INVALID_STATE;
        }
        const int64_t refresh_start_us = esp_timer_get_time();
        stream_ready = false;
        stats = {};
        stats.full = true;
        stats.window = {0, 0, kWidth, kHeight};
        stats_valid = true;

        esp_err_t err = ESP_OK;
        if (mode != PanelMode::kBw) {
            // Coming back from a 4-level frame: SWRESET restores the OTP LUT.
            err = InitBw();
        }
        const int64_t after_setup = esp_timer_get_time();
        // Load the same frame into both the "previous" and "current" RAM banks
        // so the controller's differential waveform sees no stale ghosting and
        // a valid baseline is left in place for a following partial refresh.
        if (err == ESP_OK) err = SetRamArea(0, 0, kWidth, kHeight);
        if (err == ESP_OK) err = WriteImageBank(
            0x26, framebuffer, ZECTRIX_EPD_1BPP_FRAME_BYTES);
        const int64_t after_old = esp_timer_get_time();
        if (err == ESP_OK) err = SetRamArea(0, 0, kWidth, kHeight);
        if (err == ESP_OK) err = WriteImageBank(
            0x24, framebuffer, ZECTRIX_EPD_1BPP_FRAME_BYTES);
        const int64_t after_new = esp_timer_get_time();
        if (err == ESP_OK) err = UpdateFull();
        const int64_t after_update = esp_timer_get_time();
        stats.setup_us = after_setup - refresh_start_us;
        stats.old_ram_us = after_old - after_setup;
        stats.new_ram_us = after_new - after_old;
        stats.waveform_us = after_update - after_new;
        stats.ram_bytes = 2 * ZECTRIX_EPD_1BPP_FRAME_BYTES;
        if (err == ESP_OK) {
            if (shadow != framebuffer) std::memcpy(shadow, framebuffer, size);
            shadow_valid = true;
            partial_since_full = 0;
        } else {
            shadow_valid = false;
        }
        stats.total_us = esp_timer_get_time() - refresh_start_us;
        ESP_LOGI(kTag, "full refresh finished in %lld ms: %s",
                 static_cast<long long>((esp_timer_get_time() - refresh_start_us) / 1000),
                 esp_err_to_name(err));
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
        const esp_err_t err = InitBw();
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
        shadow_valid = false;
        stream_ready = false;
        controller_ready = false;
        mode = PanelMode::kNone;
        partial_since_full = 0;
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
    config->controller = ZECTRIX_EPD_CONTROLLER_SSD1683;
}

extern "C" void zectrix_epd_get_config(zectrix_epd_controller_t controller,
                                       zectrix_epd_config_t* config) {
    zectrix_epd_get_default_config(config);
    if (config != nullptr) {
        config->controller = controller;
    }
}

/** True when the requested controller was compiled into this build. */
bool IsControllerCompiled(zectrix_epd_controller_t controller) {
    if (controller == ZECTRIX_EPD_CONTROLLER_SSD1683) {
        return true;
    }
#if ZECTRIX_EPD_UC8176_ENABLED
    return controller == ZECTRIX_EPD_CONTROLLER_UC8176;
#else
    return false;
#endif
}

extern "C" esp_err_t zectrix_epd_new(const zectrix_epd_config_t* config,
                                      zectrix_epd_handle_t* out_handle) {
    if (out_handle != nullptr) {
        *out_handle = nullptr;
    }
    if (config == nullptr || out_handle == nullptr || config->spi_clock_hz <= 0 ||
        config->busy_timeout_ms == 0 ||
        !IsControllerCompiled(config->controller) ||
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

extern "C" bool zectrix_epd_supports_gray4(zectrix_epd_handle_t handle) {
#if ZECTRIX_EPD_GRAY4_ENABLED
    if (handle == nullptr) return false;
    MutexGuard guard(handle->mutex);
    return guard.locked();
#else
    (void)handle;
    return false;  // No 4-level support in this build.
#endif
}

extern "C" esp_err_t zectrix_epd_set_gray4_lut(zectrix_epd_handle_t handle,
                                               const uint8_t* lut,
                                               size_t lut_size) {
#if !ZECTRIX_EPD_GRAY4_ENABLED
    (void)handle;
    (void)lut;
    (void)lut_size;
    return ESP_ERR_NOT_SUPPORTED;  // No 4-level support in this build.
#else
    if (handle == nullptr || lut == nullptr ||
        lut_size != ZECTRIX_EPD_4GRAY_LUT_BYTES) {
        return ESP_ERR_INVALID_ARG;
    }
    MutexGuard guard(handle->mutex);
    if (!guard.locked()) return ESP_FAIL;
    std::copy(lut, lut + lut_size, handle->gray4_lut.begin());
    // The next 4-level refresh re-uploads the LUT, so drop the cached mode.
    handle->mode = handle->mode == PanelMode::kGray4 ? PanelMode::kNone
                                                     : handle->mode;
    return ESP_OK;
#endif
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
    return handle->RefreshFullLocked(framebuffer, framebuffer_size);
}

extern "C" esp_err_t zectrix_epd_set_partial_profile(
    zectrix_epd_handle_t handle, zectrix_epd_partial_profile_t profile) {
    if (handle == nullptr || profile < ZECTRIX_EPD_PARTIAL_BASELINE ||
        profile > ZECTRIX_EPD_PARTIAL_WINDOW) return ESP_ERR_INVALID_ARG;
    if (profile != ZECTRIX_EPD_PARTIAL_BASELINE && !handle->IsUc8176()) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    MutexGuard guard(handle->mutex);
    if (!guard.locked()) return ESP_FAIL;
    handle->partial_profile = profile;
    handle->stream_ready = false;
    return ESP_OK;
}

extern "C" esp_err_t zectrix_epd_get_refresh_stats(
    zectrix_epd_handle_t handle, zectrix_epd_refresh_stats_t* stats) {
    if (handle == nullptr || stats == nullptr) return ESP_ERR_INVALID_ARG;
    MutexGuard guard(handle->mutex);
    if (!guard.locked()) return ESP_FAIL;
    if (!handle->stats_valid) return ESP_ERR_INVALID_STATE;
    *stats = handle->stats;
    return ESP_OK;
}

extern "C" esp_err_t zectrix_epd_set_partial_refresh_limit(
    zectrix_epd_handle_t handle, uint16_t limit) {
    if (handle == nullptr || limit > 16) return ESP_ERR_INVALID_ARG;
#if ZECTRIX_EPD_UC8176_ENABLED
    if (!handle->IsUc8176()) return ESP_ERR_NOT_SUPPORTED;
    MutexGuard guard(handle->mutex);
    if (!guard.locked()) return ESP_FAIL;
    handle->partial_refresh_limit = limit == 0 ? kUc8176PartialLimit : limit;
    return ESP_OK;
#else
    return ESP_ERR_NOT_SUPPORTED;
#endif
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
#if ZECTRIX_EPD_UC8176_ENABLED
    // Default: one global update after 10 partials. Cadence tests can request
    // up to 16 without changing other scenes' default policy.
    if (handle->IsUc8176() &&
        handle->partial_since_full >= handle->partial_refresh_limit) {
        // A promoted request must include its new patch, otherwise the caller
        // advances the video while the glass still shows the previous frame.
        zectrix_epd_frame::MergeWindow(handle->shadow, kWidth, rect->x, rect->y,
                                        rect->width, rect->height, pixels);
        return handle->RefreshFullLocked(handle->shadow, ZECTRIX_EPD_1BPP_FRAME_BYTES);
    }
#endif

    const int64_t refresh_start_us = esp_timer_get_time();
    handle->stats = {};
    handle->stats.window = *rect;
    handle->stats_valid = true;

    esp_err_t err = ESP_OK;
#if ZECTRIX_EPD_UC8176_ENABLED
    if (handle->IsUc8176()) {
        // This path owns both old/new bank writes and the shadow merge;
        // the selected profile determines the transfer window.
        err = handle->RefreshPartialUc8176(rect, pixels);
    } else {
        err = handle->RefreshPartialSsd1683(rect, pixels, pixels_size);
    }
#else
    err = handle->RefreshPartialSsd1683(rect, pixels, pixels_size);
#endif
    if (err == ESP_OK) {
        ++handle->partial_since_full;
    } else {
        // A timeout can leave the physical window partially updated. Refuse
        // further partial refreshes until a full 1bpp refresh re-establishes
        // a trustworthy baseline in both controller RAM banks.
        handle->shadow_valid = false;
        handle->stream_ready = false;
    }
    handle->stats.total_us = esp_timer_get_time() - refresh_start_us;
    ESP_LOGI(kTag, "partial refresh finished in %lld ms: %s",
             static_cast<long long>((esp_timer_get_time() - refresh_start_us) / 1000),
             esp_err_to_name(err));
    return err;
}

extern "C" esp_err_t zectrix_epd_refresh_full_4gray(zectrix_epd_handle_t handle,
                                                    const uint8_t* framebuffer,
                                                    size_t framebuffer_size) {
#if !ZECTRIX_EPD_GRAY4_ENABLED
    (void)handle;
    (void)framebuffer;
    (void)framebuffer_size;
    return ESP_ERR_NOT_SUPPORTED;  // No 4-level support in this build.
#else
    if (handle == nullptr || framebuffer == nullptr ||
        framebuffer_size != ZECTRIX_EPD_4GRAY_FRAME_BYTES) {
        return ESP_ERR_INVALID_ARG;
    }
    MutexGuard guard(handle->mutex);
    if (!guard.locked()) return ESP_FAIL;
    if (!handle->powered || !handle->controller_ready) {
        return ESP_ERR_INVALID_STATE;
    }

    const int64_t refresh_start_us = esp_timer_get_time();
    handle->stream_ready = false;
    handle->stats_valid = false;

    esp_err_t err = ESP_OK;
    if (handle->mode != PanelMode::kGray4) {
        err = handle->InitGray4();
        handle->mode = err == ESP_OK ? PanelMode::kGray4 : PanelMode::kNone;
        handle->controller_ready = err == ESP_OK;
    }
    const int64_t after_init_us = esp_timer_get_time();
    // 0x24 holds bit0 of the pixel value, 0x26 holds bit1.
    if (err == ESP_OK) {
        err = handle->WriteGray4Plane(0x24, framebuffer, 0);
    }
    const int64_t after_plane0_us = esp_timer_get_time();
    if (err == ESP_OK) {
        err = handle->WriteGray4Plane(0x26, framebuffer, 1);
    }
    const int64_t after_plane1_us = esp_timer_get_time();
    if (err == ESP_OK) err = handle->UpdateGray4();
    const int64_t after_update_us = esp_timer_get_time();
    if (err != ESP_OK) {
        // A 4-level frame no longer matches the 1bpp baseline.
        handle->shadow_valid = false;
    } else {
        handle->shadow_valid = false;
        handle->partial_since_full = 0;
    }
    // The waveform dominates a 4-level frame; this split makes it obvious
    // whether a slow frame is the panel or the transport.
    ESP_LOGI(kTag,
             "4-level breakdown: init %lld ms, plane0 %lld ms, plane1 %lld ms, "
             "waveform %lld ms",
             static_cast<long long>((after_init_us - refresh_start_us) / 1000),
             static_cast<long long>((after_plane0_us - after_init_us) / 1000),
             static_cast<long long>((after_plane1_us - after_plane0_us) / 1000),
             static_cast<long long>((after_update_us - after_plane1_us) / 1000));
    ESP_LOGI(kTag, "4-level refresh finished in %lld ms: %s",
             static_cast<long long>((esp_timer_get_time() - refresh_start_us) / 1000),
             esp_err_to_name(err));
    return err;
#endif  // ZECTRIX_EPD_GRAY4_ENABLED
}
