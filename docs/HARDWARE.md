# RockBase-iot NM-EPD-420-BW hardware map

The standalone board adapter is in `components/zectrix_board`. The target is
the RockBase-iot NM-EPD-420-BW: ESP32-S3, 4.2-inch 400x300 GYE042A87 panel,
SSD1683 controller, ES8311 audio and battery ADC.

## GPIO map

| Function | GPIO / address | Notes |
| --- | --- | --- |
| EPD SCK / MOSI | GPIO2 / GPIO1 | SPI2/FSPI, write-only |
| EPD CS / DC / RST / BUSY | GPIO46 / 4 / 5 / 6 | SSD1683; BUSY active high |
| BOOT button | GPIO0 | Active low; OK action |
| USER button | GPIO45 | Active low; navigation and shutdown |
| Audio MCLK / BCLK / WS | GPIO21 / 15 / 17 | ES8311 |
| Audio data out / in | GPIO18 / 16 | ESP32 perspective |
| Speaker PA / codec enable | GPIO41 / 44 | Active high |
| I2C SDA / SCL | GPIO39 / 38 | ES8311 and AHT20 bus |
| Battery ADC / ADC enable | GPIO3 / GPIO43 | ADC enable active high |
| SD + LoRa SPI | GPIO9 / 10 / 11 | HSPI shared bus; not used by demo |

The EPD GPIO and SPI defaults are public through
`zectrix_epd_get_default_config()`. Applications may override any value in the
returned `zectrix_epd_config_t` before creating the driver.

## Power behavior

At boot, the demo enables the codec rail before peripheral initialization.
The EPD is reset and configured on demand before each refresh.
Audio is initialized lazily when the audio test first runs.

Battery voltage is read through the GPIO3 ADC path and displayed as both
millivolts and an estimated percentage. The NM-EPD-420-BW pin map does not
expose the legacy charger detect/full GPIO pair, so charger status is not
reported by this demo.

## Porting to another revision

1. Update `components/zectrix_board/include/zectrix_board_config.h`.
2. Confirm the EPD configuration in `components/zectrix_epd/zectrix_epd.cc`.
3. Confirm flash size, PSRAM mode and partition layout in `sdkconfig.defaults`.
4. Re-run every item in `docs/TEST_CRITERIA.md` on real hardware.
