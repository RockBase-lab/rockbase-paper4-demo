#ifndef ZECTRIX_GRAY4_CANVAS_H_
#define ZECTRIX_GRAY4_CANVAS_H_

#include <array>
#include <cstddef>
#include <cstdint>

#include "zectrix_epd.h"

/**
 * Frame buffer for 4-level (2bpp) output.
 *
 * Layout matches zectrix_epd_refresh_full_4gray(): 400x300, row-major, four
 * pixels per byte, MSB is the leftmost pixel, and each 2-bit field holds a
 * zectrix_epd_gray4_level_t value (0 black .. 3 white).
 */
class ZectrixGray4Canvas {
public:
    static constexpr int kWidth = ZECTRIX_EPD_PANEL_WIDTH;
    static constexpr int kHeight = ZECTRIX_EPD_PANEL_HEIGHT;
    static constexpr int kStride = kWidth / 4;
    static constexpr size_t kBytes = ZECTRIX_EPD_4GRAY_FRAME_BYTES;

    void Clear(uint8_t level = ZECTRIX_EPD_GRAY4_WHITE);
    void Pixel(int x, int y, uint8_t level);
    void FillRect(int x, int y, int width, int height, uint8_t level);
    void Rect(int x, int y, int width, int height, uint8_t level);
    void Line(int x0, int y0, int x1, int y1, uint8_t level);
    void DitherRect(int x, int y, int width, int height, uint8_t low,
                    uint8_t high, int amount);
    void Text(int x, int y, const char* text, int scale, uint8_t level);
    void TextCentered(int y, const char* text, int scale, uint8_t level);
    int TextWidth(const char* text, int scale) const;

    uint8_t* data() { return pixels_.data(); }
    const uint8_t* data() const { return pixels_.data(); }
    size_t size() const { return pixels_.size(); }

private:
    std::array<uint8_t, kBytes> pixels_ = {};
};

#endif  // ZECTRIX_GRAY4_CANVAS_H_
