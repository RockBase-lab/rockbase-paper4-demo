# RockBase-iot NM-EPD-420-BW E-Paper Reference Demo

English | [中文](README_zh.md)

A standalone, open-source ESP-IDF reference project for the RockBase-iot
NM-EPD-420-BW ESP32-S3 board. It evaluates the GYE042A87 400x300
black-and-white e-paper panel, SSD1683 driver, audio, Wi-Fi, battery ADC and
BOOT/USER buttons through an English on-device UI.

This project is self-contained under this directory. It does not link to the
NM-EPD-420 firmware or require LVGL. It is an evaluation and driver reference,
not a complete product firmware or cloud service.

> [!IMPORTANT]
> This project targets the black-and-white NM-EPD-420-BW hardware. Flashing
> this demo replaces the firmware currently
> installed on the connected device, so confirm the model and serial port
> before running any flash command.

![RockBase Demo animation preview](main/assets/rockbase_demo.png)

## Highlights

- 400 x 300 GYE042A87 e-paper display with SSD1683 controller
- Full-screen 1bpp refresh and SSD1683 differential partial refresh
- Display gallery with a lighthouse print, six-step footprints and a RockBase
  rotating-crystal partial-refresh animation
- Wi-Fi RF scan, acoustic speaker/microphone loopback, battery and two-button
  self-tests
- Device information page for flash, PSRAM, MAC address, peripherals and power
- Embedded proportional-width TRMNL16 ASCII bitmap font; no runtime font or
  filesystem dependency
- Long-press DOWN for 3 seconds to clear the panel and shut down
- MIT licensed; Zectrix Lab original copyright and RockBase-IoT contributions

## Quick start

Requirements: ESP-IDF 5.5.4 and a RockBase-iot NM-EPD-420-BW ESP32-S3 board.

```bash
# Run these commands from the repository root.
idf.py set-target esp32s3
idf.py build
idf.py -p /dev/ttyACM0 flash monitor
```

Replace `/dev/ttyACM0` with the board's serial port. Exit the monitor with
`Ctrl+]`. The first configure/build downloads the official
`espressif/esp_codec_dev` component.

See [docs/QUICK_START.md](docs/QUICK_START.md) for setup and troubleshooting.
For SSD1683 timing, BUSY, partial-refresh and image-corruption diagnosis, see
[docs/EPD_TROUBLESHOOTING.md](docs/EPD_TROUBLESHOOTING.md).

## Controls

| Input | Action |
| --- | --- |
| UP press | Previous item |
| DOWN press | Next item |
| OK click | Select or confirm |
| OK hold (1.5 s) | Return or cancel |
| DOWN hold (3 s) | Clear display, power down peripherals and shut down |

The home screen starts Auto Showcase after 15 seconds of inactivity. On
battery power, shutdown releases the hardware power latch. While powered over
USB, the board enters deep sleep after clearing the display.

## UI map

```text
Splash
  -> Home
    |-- Auto Showcase
    |    `-- 1bpp Full -> 1bpp Partial
     |-- Display Gallery
     |    |-- Lighthouse / Full 1bpp
     |    |-- Footprints / Partial 1bpp
     |    |-- RockBase Demo / Partial 1bpp
     |    `-- Run All Scenes
     |-- Hardware Tests
     |    |-- Run All Tests
     |    `-- Select Individual
    |         `-- Wi-Fi RF / Audio / Battery / Buttons
     |-- Device Info
     `-- About & License
```

UI partial refreshes are periodically replaced by a full refresh to limit
accumulated artifacts.

Select `DISPLAY GALLERY` -> `ROCKBASE DEMO / PARTIAL` for the embedded
400x300 monochrome animation. Artwork frames target a 600 ms interval; the
final brand frame remains visible for 3.6 seconds. The console logs each
refresh duration. `RUN ALL SCENES` includes this new scene; Auto Showcase
retains its original lighthouse/footprints sequence. See
[docs/rockbase-demo.md](docs/rockbase-demo.md) for timing, maintenance refreshes
and on-device validation.

## Configuration

Open `idf.py menuconfig`, then select **RockBase-iot NM-EPD-420 showcase**:

- `Optional Wi-Fi SSID for RF qualification`: empty means generic scan mode;
  a configured SSID requires three consecutive qualifying observations.
- `RF qualification threshold (dBm)`: default `-70`.

## Repository layout

```text
components/zectrix_epd/       Public SSD1683 display driver
components/zectrix_board/     Board pins and peripheral adapters
components/zectrix_demo_ui/   Canvas, bitmap font and English UI
components/zectrix_self_test/ Hardware test implementations
main/assets/                  Embedded display assets
tools/                        Asset and font conversion utilities
docs/                         Integration and validation guides
```

The public EPD interface is documented in
[docs/EPD_API.md](docs/EPD_API.md). Hardware pins and tests are documented in
[docs/HARDWARE.md](docs/HARDWARE.md) and
[docs/TEST_CRITERIA.md](docs/TEST_CRITERIA.md). The retained EPD fault record
and regression procedure are in
[docs/EPD_TROUBLESHOOTING.md](docs/EPD_TROUBLESHOOTING.md).

## Image asset formats

- 1bpp: 400 x 300, row-major, MSB first, `0` black and `1` white; 15,000 bytes.

Regenerate assets with:

```bash
python tools/prepare_1bpp.py input.png output.png output.bin
python tools/generate_ascii_font.py --help
```

The footprint animation generator is documented in
`tools/prepare_footprint_animation.py --help`.

## License

Copyright (c) 2026 Zectrix Lab. Copyright (c) 2026 RockBase-IoT for its
modifications and contributions. This NM-EPD-420-BW adaptation is distributed
under the [MIT License](LICENSE).

This project is a fork of the ZECTRIX NOTE4 e-paper reference demo,
[itopinion/zectrix-note4-epd-demo](https://github.com/itopinion/zectrix-note4-epd-demo)
at commit `ca285c9`, which Zectrix Lab publishes under the MIT License. It is
not an official Zectrix product and is not endorsed by Zectrix Lab. See
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for the upstream origin.

This repository is published under the `RockBase-lab` GitHub account, which
is operated by RockBase-IoT. `RockBase-lab` is the publishing account, not a
separate licensor: copyright in RockBase-IoT's modifications and
contributions stays with RockBase-IoT.
Third-party notices are listed in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). RockBase-iot names are used
only to identify compatible hardware and do not imply endorsement.
Contributions are welcome; see [CONTRIBUTING.md](CONTRIBUTING.md).

## Official links

- [RockBase-iot NM-EPD-420](https://github.com/RockBase-lab/NM-EPD-420)
- [RockBase IoT Web Flash](https://flash.rockbaseiot.com/)
