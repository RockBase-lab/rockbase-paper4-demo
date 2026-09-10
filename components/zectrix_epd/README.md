# zectrix_epd

An ESP-IDF 5.5.4+ component for the RockBase-iot NM-EPD-420-BW 4.2-inch
GYE042A87 black-and-white e-paper display with an SSD1683 controller.
The component has a single public C header, `include/zectrix_epd.h`, and does
not depend on LVGL.

Copy this directory to `components/zectrix_epd` in a third-party project. The
default pin configuration targets the NM-EPD-420-BW ESP32-S3 board and can
be overridden through `zectrix_epd_config_t`.

The API provides explicit panel reset, power-off, full 1bpp refresh and partial
1bpp refresh. See the standalone showcase's
`docs/EPD_API.md` for lifecycle, pixel formats and integration examples.

Copyright (c) 2026 Zectrix Lab. Copyright (c) 2026 RockBase-IoT for its
modifications and contributions. The NM-EPD-420-BW adaptation is licensed
under MIT; see [LICENSE](LICENSE).
