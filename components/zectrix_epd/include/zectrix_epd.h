#ifndef ZECTRIX_EPD_H_
#define ZECTRIX_EPD_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_err.h"
#include "sdkconfig.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ZECTRIX_EPD_PANEL_WIDTH 400
#define ZECTRIX_EPD_PANEL_HEIGHT 300
#define ZECTRIX_EPD_1BPP_FRAME_BYTES 15000
/** 4-level frame: 2 bits per pixel, 4 pixels per byte, MSB is the left pixel. */
#define ZECTRIX_EPD_4GRAY_FRAME_BYTES 30000
/** Size of the LUT blob accepted by zectrix_epd_set_gray4_lut(). */
#define ZECTRIX_EPD_4GRAY_LUT_BYTES 233

/**
 * Panel build switch.
 *
 * CONFIG_ZECTRIX_EPD_PANEL_UC8176 compiles the SE8340 / UC8176 sequences:
 * its initialisation, the streaming partial profile and the partial-refresh
 * cadence limit. The default build targets the SSD1683 GYE042A87 and
 * compiles none of them.
 */
#if defined(CONFIG_ZECTRIX_EPD_PANEL_UC8176)
#define ZECTRIX_EPD_UC8176_ENABLED 1
#else
#define ZECTRIX_EPD_UC8176_ENABLED 0
#endif

/**
 * 4-level (2bpp) output.
 *
 * Independent of the controller: both the UC8176 / SE8340 module and the
 * SSD1683 GYE042A87 take a custom 0x32 LUT with the two image RAM banks
 * carrying the two bits of each pixel. CONFIG_ZECTRIX_EPD_GRAY4 decides
 * whether that path is compiled at all.
 */
#if defined(CONFIG_ZECTRIX_EPD_GRAY4)
#define ZECTRIX_EPD_GRAY4_ENABLED 1
#else
#define ZECTRIX_EPD_GRAY4_ENABLED 0
#endif

/** Opaque driver instance. All public operations are synchronous. */
typedef struct zectrix_epd_t* zectrix_epd_handle_t;

/**
 * Panel controller family.
 *
 * ZECTRIX_EPD_CONTROLLER_SSD1683
 *   Good Display GYE042A87 (NM-EPD-420-BW). 0x24/0x26 banks + 0x22/0x20 master
 *   activation, BUSY high while busy, Y scan starts at row 0.
 * ZECTRIX_EPD_CONTROLLER_UC8176
 *   Qingyue KEGM042001M05 (PV420022) with the SE8340 driver IC. The SE8340
 *   speaks the UltraChip UC8176-V2 command set (0x11 entry mode, 0x44/0x45
 *   RAM window, 0x24/0x26 data, 0x22/0x20 activation), so the UC8176 sequence
 *   applies. This variant also supports 2-bit/4-level output via a custom LUT.
 */
typedef enum {
    ZECTRIX_EPD_CONTROLLER_SSD1683 = 0,
    ZECTRIX_EPD_CONTROLLER_UC8176 = 1,
} zectrix_epd_controller_t;

/** Logical 4-level pixel values used by the 2bpp frame buffer. */
typedef enum {
    ZECTRIX_EPD_GRAY4_BLACK = 0,
    ZECTRIX_EPD_GRAY4_DARK = 1,
    ZECTRIX_EPD_GRAY4_LIGHT = 2,
    ZECTRIX_EPD_GRAY4_WHITE = 3,
} zectrix_epd_gray4_level_t;

typedef struct {
    int x;
    int y;
    int width;
    int height;
} zectrix_epd_rect_t;

typedef struct {
    spi_host_device_t spi_host;
    gpio_num_t pin_cs;
    gpio_num_t pin_dc;
    gpio_num_t pin_reset;
    gpio_num_t pin_busy;
    gpio_num_t pin_mosi;
    gpio_num_t pin_sclk;
    gpio_num_t pin_power;
    int spi_clock_hz;
    uint32_t busy_timeout_ms;
    bool initialize_spi_bus;
    zectrix_epd_controller_t controller;
} zectrix_epd_config_t;

/** Fill config with the pinout used by the RockBase-iot NM-EPD-420-BW board. */
void zectrix_epd_get_default_config(zectrix_epd_config_t* config);

/**
 * Fill config with the NM-EPD-420-BW pinout and the requested controller.
 *
 * Both 4.2" panels are wired to the same FPC, so only the controller
 * initialisation differs.
 */
void zectrix_epd_get_config(zectrix_epd_controller_t controller,
                            zectrix_epd_config_t* config);

/** Allocate the driver and configure GPIO/SPI. The panel power stays off. */
esp_err_t zectrix_epd_new(const zectrix_epd_config_t* config,
                          zectrix_epd_handle_t* out_handle);

/** Release the driver. Powers the panel off first when necessary. */
esp_err_t zectrix_epd_del(zectrix_epd_handle_t handle);

/** Reset the panel controller and reload its power-on configuration. */
esp_err_t zectrix_epd_power_on(zectrix_epd_handle_t handle);

/** Power down the analog/booster stage (and the external rail, if any). */
esp_err_t zectrix_epd_power_off(zectrix_epd_handle_t handle);

/** True after power_on and before power_off. */
bool zectrix_epd_is_powered(zectrix_epd_handle_t handle);

/** True when the configured controller can render 4 levels. */
bool zectrix_epd_supports_gray4(zectrix_epd_handle_t handle);

/**
 * Full-screen black/white refresh.
 *
 * Format: 400x300, row-major, MSB first, 1=white and 0=black.
 * The buffer must contain exactly ZECTRIX_EPD_1BPP_FRAME_BYTES bytes.
 */
esp_err_t zectrix_epd_refresh_full_1bpp(zectrix_epd_handle_t handle,
                                        const uint8_t* framebuffer,
                                        size_t framebuffer_size);

/**
 * Partial black/white refresh.
 *
 * pixels contains a tightly packed rect.width x rect.height bitmap using the
 * same MSB-first, 1=white convention as full refresh. Each source row starts
 * at the next byte. rect.x and rect.width must be multiples of 8: the
 * controller addresses its RAM in byte (8 pixel) columns. A successful full
 * 1bpp refresh must precede partial use so the controller's internal
 * previous-image RAM holds a valid baseline.
 */
esp_err_t zectrix_epd_refresh_partial_1bpp(zectrix_epd_handle_t handle,
                                           const zectrix_epd_rect_t* rect,
                                           const uint8_t* pixels,
                                           size_t pixels_size);

/** Opt-in experiments for the configured SE8340 path; baseline is the default.
 * STREAM retains the oscillator/clock using 0xFC (analog still disabled after
 * update), WINDOW additionally limits RAM writes to the requested rectangle.
 * WINDOW is unqualified: missing regions/ghosting were observed on the test
 * panel; its gallery entry is disabled by default.
 * OTP, voltages and SPI rate are unchanged. Actual panel compatibility and
 * optical quality must be verified. SSD1683 supports BASELINE only.
 */
typedef enum {
    ZECTRIX_EPD_PARTIAL_BASELINE = 0,
    ZECTRIX_EPD_PARTIAL_STREAM = 1,
    ZECTRIX_EPD_PARTIAL_WINDOW = 2,
} zectrix_epd_partial_profile_t;

typedef struct {
    int64_t total_us, setup_us, old_ram_us, merge_us, new_ram_us, waveform_us;
    uint32_t ram_bytes;
    zectrix_epd_rect_t window;
    bool full;
} zectrix_epd_refresh_stats_t;

/** Changes session policy only; reset/full/off/error also end a stream session. */
esp_err_t zectrix_epd_set_partial_profile(zectrix_epd_handle_t handle,
                                         zectrix_epd_partial_profile_t profile);
/** Last attempted 1bpp refresh timings; BUSY phase includes activation commands.
 * Detailed stage timings/ram_bytes are available for full updates and SE8340
 * partial updates. SSD1683 partial updates currently report total_us only.
 */
esp_err_t zectrix_epd_get_refresh_stats(zectrix_epd_handle_t handle,
                                       zectrix_epd_refresh_stats_t* stats);

/**
 * UC8176 refresh-cadence test override: 1..16 consecutive partial updates.
 * Pass 0 to restore the datasheet default of 10. Does not reset the counter.
 * SSD1683 returns ESP_ERR_NOT_SUPPORTED. Restore the default after testing.
 */
esp_err_t zectrix_epd_set_partial_refresh_limit(zectrix_epd_handle_t handle,
                                                uint16_t limit);

/**
 * Full-screen 4-level refresh (2bpp).
 *
 * Format: 400x300, row-major, 4 pixels per byte, MSB is the leftmost pixel.
 * Each 2-bit field is a zectrix_epd_gray4_level_t value:
 *   0b00 black, 0b01 dark gray, 0b10 light gray, 0b11 white.
 * The buffer must contain exactly ZECTRIX_EPD_4GRAY_FRAME_BYTES bytes.
 *
 * The panel's OTP waveform is black/white only, so the driver uploads a
 * 4-level LUT (0x32 block) and runs the 0x22=0xCF master activation. The
 * default LUT is the published 400x300 4-level waveform for this panel class;
 * use zectrix_epd_set_gray4_lut() to install the waveform supplied by the
 * panel vendor instead. The SSD1683 sequence adds the 0x01 MUX and the 0x18
 * temperature-sensor setup that the UC8176 path does not need.
 *
 * A 4-level refresh invalidates the 1bpp partial-refresh baseline, so a full
 * 1bpp refresh is required before the next partial update.
 *
 * Only declared as a real entry point when ZECTRIX_EPD_GRAY4_ENABLED is 1;
 * otherwise it is a stub that returns ESP_ERR_NOT_SUPPORTED, so callers can
 * keep a single source tree for both panel builds.
 */
esp_err_t zectrix_epd_refresh_full_4gray(zectrix_epd_handle_t handle,
                                         const uint8_t* framebuffer,
                                         size_t framebuffer_size);

/**
 * Override the 4-level LUT used by zectrix_epd_refresh_full_4gray().
 *
 * lut must hold ZECTRIX_EPD_4GRAY_LUT_BYTES bytes laid out as: the 227-byte
 * 0x32 block, then the 0x3F option byte, then VGH (0x03), VSH1/VSH2/VSL
 * (0x04 x3) and VCOM (0x2C). The blob is copied; the caller keeps ownership.
 * Takes effect on the next 4-level refresh. Returns ESP_ERR_NOT_SUPPORTED in
 * a black/white only build.
 */
esp_err_t zectrix_epd_set_gray4_lut(zectrix_epd_handle_t handle,
                                    const uint8_t* lut, size_t lut_size);

#ifdef __cplusplus
}
#endif

#endif  // ZECTRIX_EPD_H_
