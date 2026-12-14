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

## RockBase Paper4 v1.1 (three keys)

Selected with `CONFIG_ZECTRIX_BOARD_ROCKBASE_PAPER4`. Build recipe, key
semantics and acceptance steps: [docs/rockbase-paper4_zh.md](rockbase-paper4_zh.md).
The pin map follows `src/config.h` of
[gitee.com/Rockbase-iot/RockBase-Paper4](https://gitee.com/Rockbase-iot/RockBase-Paper4).

| Function | GPIO / address | Notes |
| --- | --- | --- |
| EPD SCK / MOSI | GPIO2 / GPIO1 | identical to NM-EPD-420-BW |
| EPD CS / DC / RST / BUSY | GPIO46 / 4 / **43** / 6 | v1.1 moved RST off GPIO5; GPIO43 is also U0TXD |
| UP / DOWN / AI (BOOT) | GPIO45 / GPIO48 / GPIO0 | active low, external pull-ups |
| Audio MCLK / BCLK / WS | GPIO21 / 15 / 17 | ES8311 |
| Audio data out / in | GPIO18 / 16 | ESP32 perspective |
| Codec + PA enable | GPIO41 | codec and PA share one enable net |
| I2C SDA / SCL | GPIO39 / 38 | pull-ups are powered from GPIO40 |
| Battery ADC / rail enable | GPIO3 / GPIO40 | GPIO40 stays HIGH for the whole session |
| WS2812 data | GPIO44 | must never be driven as a rail enable |

Console: USB Serial/JTAG only. A UART0 console would pulse the panel reset line
on every log line, so `cmake/zectrix_board_switch.cmake` fails the configure
when a UART console is selected together with this board.

Only GPIO0-21 belong to VDD3P3_RTC, so UP (45) and DOWN (48) cannot wake the
chip from deep sleep; the AI key on GPIO0 can.

## Porting to another revision

1. Update `components/zectrix_board/include/zectrix_board_config.h`.
2. Confirm the EPD configuration in `components/zectrix_epd/zectrix_epd.cc`.
3. Confirm flash size, PSRAM mode and partition layout in `sdkconfig.defaults`.
4. Re-run every item in `docs/TEST_CRITERIA.md` on real hardware.
