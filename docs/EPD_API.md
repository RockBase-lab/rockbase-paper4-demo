# NM-EPD-420-BW EPD component API

Copy `components/zectrix_epd` into an ESP-IDF 5.5.4+ project and add
`zectrix_epd` to the consuming component's `REQUIRES` list. The public API is
the C header `zectrix_epd.h`, so it can be called from C or C++.

## Lifecycle

```c
zectrix_epd_config_t config;
zectrix_epd_get_default_config(&config);

zectrix_epd_handle_t epd = NULL;
ESP_ERROR_CHECK(zectrix_epd_new(&config, &epd));
ESP_ERROR_CHECK(zectrix_epd_power_on(epd));

// Perform one or more valid refresh operations here.

ESP_ERROR_CHECK(zectrix_epd_power_off(epd));
ESP_ERROR_CHECK(zectrix_epd_del(epd));
```

`zectrix_epd_new()` configures GPIO and SPI for the RockBase-iot NM-EPD-420-BW
board. All refresh functions are synchronous: they return after the BUSY
handshake completes or the configured timeout expires.

## Full 1bpp refresh

```c
uint8_t frame[ZECTRIX_EPD_1BPP_FRAME_BYTES];
memset(frame, 0xFF, sizeof(frame));  // White
ESP_ERROR_CHECK(zectrix_epd_refresh_full_1bpp(epd, frame, sizeof(frame)));
```

The image is 400 x 300, row-major and MSB first. `0` is black, `1` is white.
The buffer must be exactly 15,000 bytes.

## Partial 1bpp refresh

```c
zectrix_epd_rect_t rect = {.x = 80, .y = 96, .width = 64, .height = 32};
uint8_t patch[(64 / 8) * 32];
memset(patch, 0x00, sizeof(patch));
ESP_ERROR_CHECK(zectrix_epd_refresh_partial_1bpp(
    epd, &rect, patch, sizeof(patch)));
```

A successful full 1bpp refresh must establish the base image before any
partial update. The patch is tightly packed by row. Keep coordinates inside
the 400 x 300 panel and supply `ceil(width / 8) * height` bytes. Applications
should occasionally perform a full refresh to control ghosting.

The driver writes the new partial patch to the SSD1683 current-image RAM before
the refresh, then synchronizes that same patch to both image RAM banks after a
successful refresh. Each partial transfer must send exactly its patch byte
count, never the 15,000-byte full-frame size. See
[EPD troubleshooting and fault record](EPD_TROUBLESHOOTING.md) for the
controller RAM model, log interpretation and regression checklist.

## Controller selection

For UC8176 refresh-cadence testing,
`zectrix_epd_set_partial_refresh_limit(epd, 16)` temporarily allows up to 16
consecutive partial updates. Values 1..16 are accepted; 0 restores the default
of 10. This does not reset the partial counter. Restore the default when the
test ends, including on cancellation or refresh error. SSD1683 returns
`ESP_ERR_NOT_SUPPORTED`. The RockBase Demo uses this override for its 16
updates after the initial full refresh, including the final brand frame.

Two 400x300 controllers share the same wiring on the NM-EPD-420 board:

| Value | Panel | Mode |
| --- | --- | --- |
| `ZECTRIX_EPD_CONTROLLER_SSD1683` | Good Display GYE042A87 (default) | black/white |
| `ZECTRIX_EPD_CONTROLLER_UC8176` | Qingyue KEGM042001M05 (SE8340) | black/white + 4-level |

```c
zectrix_epd_config_t config;
zectrix_epd_get_config(ZECTRIX_EPD_CONTROLLER_UC8176, &config);
```

`zectrix_epd_get_default_config()` keeps returning the SSD1683 configuration so
existing boards are unaffected. `zectrix_epd_supports_gray4()` reports whether
the configured controller can render four levels.

Controller support is also a build-time decision. The project Kconfig choice
(`ZECTRIX_EPD_PANEL_SSD1683` by default, `ZECTRIX_EPD_PANEL_UC8176` for the
4-level module) drives `ZECTRIX_EPD_UC8176_ENABLED` in `zectrix_epd.h`:

| Build | UC8176 / 4-level code | `ZECTRIX_EPD_UC8176_ENABLED` |
| --- | --- | --- |
| SSD1683 (default) | not compiled, no LUT table linked | `0` |
| SE8340 / UC8176 | compiled | `1` |

In a black/white build `zectrix_epd_new()` rejects
`ZECTRIX_EPD_CONTROLLER_UC8176` with `ESP_ERR_INVALID_ARG`, and the 4-level
entry points stay declared but return `ESP_ERR_NOT_SUPPORTED`, so shared
application code still compiles against either configuration.

## Full 4-level (2bpp) refresh

```c
uint8_t frame[ZECTRIX_EPD_4GRAY_FRAME_BYTES];
memset(frame, 0xFF, sizeof(frame));  // White
ESP_ERROR_CHECK(zectrix_epd_refresh_full_4gray(epd, frame, sizeof(frame)));
```

Format: 400 x 300, row-major, four pixels per byte, MSB is the leftmost pixel.
Each 2-bit field is `00` black, `01` dark gray, `10` light gray, `11` white.
The buffer must be exactly 30,000 bytes.

Only the UC8176 class controller supports this; anything else returns
`ESP_ERR_NOT_SUPPORTED`. The panel OTP only stores a black/white waveform, so
the driver uploads a 233-byte 4-level LUT to register `0x32` before refreshing
and activates with `0x22 = 0xCF`. A 4-level refresh invalidates the 1bpp
partial baseline and the driver re-initialises black/white mode on the next
1bpp refresh.

`zectrix_epd_set_gray4_lut()` replaces the built-in waveform. Use it when the
panel vendor supplies a waveform tuned for their film; see
[4gray-se8340.md](4gray-se8340.md) for the blob layout and the measurement
checklist.

## Error handling

The API returns standard `esp_err_t` values. Common errors include
`ESP_ERR_INVALID_ARG`, `ESP_ERR_INVALID_SIZE`, `ESP_ERR_INVALID_STATE` and
`ESP_ERR_TIMEOUT`. Avoid `ESP_ERROR_CHECK` in a long-running product UI if a
recoverable screen error should not reboot the device; log and handle the
return value instead. Successful full and partial refreshes log their elapsed
time through the `zectrix_epd` tag.

## SPI ownership

The default configuration initializes the SPI bus. Set
`initialize_spi_bus = false` only when the application already owns and has
configured the selected SPI host with compatible pins and DMA settings.
